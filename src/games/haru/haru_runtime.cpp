#include "games/haru/haru_runtime.h"

#include <mach-o/dyld.h>
#include <mach-o/getsect.h>

#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

#include "utils/log.h"

namespace unideskinput {

namespace {

constexpr uint32_t kMetadataMagic = 0xFAB11BAF;
constexpr int32_t kMetadataVersion = 31;

constexpr const char* kCoreModule = "UnityEngine.CoreModule.dll";
constexpr const char* kInputModule = "UnityEngine.InputLegacyModule.dll";

struct MetadataSection {
  uint32_t offset;
  int32_t size;
};

struct MetadataHeader {
  uint32_t magic;
  int32_t version;
  MetadataSection string_literals;
  MetadataSection string_literal_data;
  MetadataSection strings;
  MetadataSection events;
  MetadataSection properties;
  MetadataSection methods;
  MetadataSection unused[13];
  MetadataSection type_definitions;
  MetadataSection images;
};
static_assert(offsetof(MetadataHeader, type_definitions) == 160);

struct ImageDefinition {
  uint32_t name;
  int32_t assembly;
  int32_t type_start;
  uint32_t type_count;
  uint32_t unused[6];
};
static_assert(sizeof(ImageDefinition) == 40);

struct TypeDefinition {
  uint32_t name;
  uint32_t name_space;
  uint32_t unused0[7];
  int32_t method_start;
  uint32_t unused1[6];
  uint16_t method_count;
  uint16_t unused2[7];
  uint32_t bitfield;
  uint32_t token;
};
static_assert(sizeof(TypeDefinition) == 88);

struct MethodDefinition {
  uint32_t name;
  uint32_t unused0[5];
  uint32_t token;
  uint16_t unused1[3];
  uint16_t parameter_count;
};
static_assert(sizeof(MethodDefinition) == 36);

// Leading fields of Il2CppCodeGenModule.
struct CodeGenModule {
  const char* name;
  uint32_t method_pointer_count;
  void* const* method_pointers;
};

struct ManagedString {
  void* klass;
  void* monitor;
  int32_t length;
  char16_t chars[1];
};

struct Range {
  uintptr_t begin = 0;
  uintptr_t end = 0;

  bool Contains(const void* pointer, size_t size) const {
    const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
    return address >= begin && address < end && size <= end - address;
  }
};

Range GetSegment(const mach_header_64* header, const char* name) {
  unsigned long size = 0;
  uint8_t* data = getsegmentdata(header, name, &size);
  const uintptr_t begin = reinterpret_cast<uintptr_t>(data);
  return {begin, begin + size};
}

bool EndsWith(const std::string& text, const std::string& suffix) {
  return text.size() >= suffix.size() &&
      text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

const mach_header_64* FindUnityImage() {
  for (uint32_t i = 0; i < _dyld_image_count(); i++) {
    const char* name = _dyld_get_image_name(i);
    if (name != nullptr &&
        EndsWith(name, "/UnityFramework.framework/UnityFramework")) {
      return reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(i));
    }
  }
  return nullptr;
}

}  // namespace

HaruIl2CppRuntime::HaruIl2CppRuntime(std::string unity_library_path,
    std::function<void()> on_connected)
    : unity_library_path_(std::move(unity_library_path)),
      on_connected_(std::move(on_connected)) {}

void HaruIl2CppRuntime::SetReady() {
  ready_ = true;
}

bool HaruIl2CppRuntime::LoadMetadata() {
  const size_t frameworks = unity_library_path_.rfind("/Frameworks/");
  if (frameworks == std::string::npos) {
    return false;
  }
  std::ifstream file(unity_library_path_.substr(0, frameworks) +
          "/Data/Managed/Metadata/global-metadata.dat",
      std::ios::binary);
  metadata_.assign(std::istreambuf_iterator<char>(file), {});

  if (metadata_.size() < sizeof(MetadataHeader)) {
    return false;
  }
  const auto* header = reinterpret_cast<const MetadataHeader*>(metadata_.data());
  if (header->magic != kMetadataMagic || header->version != kMetadataVersion) {
    return false;
  }
  for (const MetadataSection& section : {header->strings, header->methods,
           header->type_definitions, header->images}) {
    if (section.size < 0 ||
        uint64_t{section.offset} + section.size > metadata_.size()) {
      return false;
    }
  }
  return true;
}

bool HaruIl2CppRuntime::Connect() {
  if (metadata_.empty() && !LoadMetadata()) {
    metadata_.clear();
    LogError("haru: global-metadata.dat is missing or has an unsupported format");
    return false;
  }

  header_ = FindUnityImage();
  if (header_ == nullptr) {
    return false;
  }

  on_connected_();
  return true;
}

bool HaruIl2CppRuntime::IsReady() {
  return ready_;
}

bool HaruIl2CppRuntime::CanResolveInternalCalls() const {
  return true;
}

void* const* HaruIl2CppRuntime::FindMethodPointers(const char* assembly,
    uint32_t* count) const {
  const Range text = GetSegment(header_, "__TEXT");
  const Range segments[] = {
      GetSegment(header_, "__DATA_CONST"), GetSegment(header_, "__DATA")};
  const size_t name_size = strlen(assembly) + 1;

  for (const Range& segment : segments) {
    for (uintptr_t address = segment.begin;
         address + sizeof(CodeGenModule) <= segment.end;
         address += sizeof(void*)) {
      const auto* module = reinterpret_cast<const CodeGenModule*>(address);
      if (!text.Contains(module->name, name_size) ||
          memcmp(module->name, assembly, name_size) != 0) {
        continue;
      }
      const size_t size = size_t{module->method_pointer_count} * sizeof(void*);
      if (size != 0 && (segments[0].Contains(module->method_pointers, size) ||
              segments[1].Contains(module->method_pointers, size))) {
        *count = module->method_pointer_count;
        return module->method_pointers;
      }
    }
  }
  return nullptr;
}

void* HaruIl2CppRuntime::FindMethod(const char* assembly,
    const char* name_space, const char* klass, const char* method,
    int parameter_count) const {
  const uint8_t* data = metadata_.data();
  const auto* header = reinterpret_cast<const MetadataHeader*>(data);
  const auto* images = reinterpret_cast<const ImageDefinition*>(data + header->images.offset);
  const auto* types = reinterpret_cast<const TypeDefinition*>(data + header->type_definitions.offset);
  const auto* methods = reinterpret_cast<const MethodDefinition*>(data + header->methods.offset);
  const auto equals = [&](uint32_t index, const char* text) {
    return strcmp(reinterpret_cast<const char*>(data + header->strings.offset + index), text) == 0;
  };

  for (size_t i = 0; i < header->images.size / sizeof(ImageDefinition); i++) {
    if (!equals(images[i].name, assembly)) {
      continue;
    }
    for (uint32_t j = 0; j < images[i].type_count; j++) {
      const TypeDefinition& type = types[images[i].type_start + j];
      if (!equals(type.name, klass) || !equals(type.name_space, name_space)) {
        continue;
      }
      for (int k = 0; k < type.method_count; k++) {
        const MethodDefinition& candidate = methods[type.method_start + k];
        if (candidate.parameter_count != parameter_count ||
            !equals(candidate.name, method)) {
          continue;
        }
        uint32_t count = 0;
        void* const* pointers = FindMethodPointers(assembly, &count);
        const uint32_t index = (candidate.token & 0xFFFFFF) - 1;
        if (pointers != nullptr && index < count) {
          return pointers[index];
        }
      }
    }
  }

  LogError((std::string("haru: method not found: ") + klass + "." + method).c_str());
  return nullptr;
}

void* HaruIl2CppRuntime::FindInputMethod(const char* method,
    int parameter_count) const {
  return FindMethod(kInputModule, "UnityEngine", "Input", method, parameter_count);
}

int HaruIl2CppRuntime::GetInstructionCount(const char* assembly,
    void* func) const {
  uint32_t count = 0;
  void* const* pointers = FindMethodPointers(assembly, &count);
  const uintptr_t begin = reinterpret_cast<uintptr_t>(func);
  uintptr_t end = UINTPTR_MAX;
  for (uint32_t i = 0; i < count; i++) {
    const uintptr_t address = reinterpret_cast<uintptr_t>(pointers[i]);
    if (address > begin && address < end) {
      end = address;
    }
  }
  return end != UINTPTR_MAX ? static_cast<int>((end - begin) / sizeof(uint32_t)) : 0;
}

void* HaruIl2CppRuntime::FindCursorMethod(const char* method,
    int parameter_count) const {
  return FindMethod(kCoreModule, "UnityEngine", "Cursor", method, parameter_count);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Input_GetMousePresent() {
  return FindInputMethod("get_mousePresent", 0);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Input_GetMousePosition() {
  return FindInputMethod("get_mousePosition", 0);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Input_GetMouseScrollDelta() {
  return FindInputMethod("get_mouseScrollDelta", 0);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Input_GetAxis() {
  return FindInputMethod("GetAxis", 1);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Input_GetAxisRaw() {
  return FindInputMethod("GetAxisRaw", 1);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Input_GetTouchCount() {
  return FindInputMethod("get_touchCount", 0);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Input_GetTouch() {
  return FindInputMethod("GetTouch", 1);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Cursor_SetVisible() {
  return FindCursorMethod("set_visible", 1);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Cursor_SetLockState() {
  return FindCursorMethod("set_lockState", 1);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Cursor_GetVisible() {
  return FindCursorMethod("get_visible", 0);
}

void* HaruIl2CppRuntime::GetMethodPointer_UnityEngine_Cursor_GetLockState() {
  return FindCursorMethod("get_lockState", 0);
}

// The game does not ship the new input system.
void* HaruIl2CppRuntime::UnityEngine_InputSystem_AddDevice(const char*) {
  return nullptr;
}

void HaruIl2CppRuntime::UnityEngine_StateEvent_From(void*,
    il2cpp::core::UnityEngine::InputEventPtr* event_ptr) {
  event_ptr->m_EventPtr = nullptr;
}

void HaruIl2CppRuntime::UnityEngine_InputSystem_QueueEvent(
    il2cpp::core::UnityEngine::InputEventPtr) {}

int HaruIl2CppRuntime::UnityEngine_Screen_GetWidth() {
  static auto func = reinterpret_cast<int (*)(void*)>(
      FindMethod(kCoreModule, "UnityEngine", "Screen", "get_width", 0));
  return func != nullptr ? func(nullptr) : 0;
}

int HaruIl2CppRuntime::UnityEngine_Screen_GetHeight() {
  static auto func = reinterpret_cast<int (*)(void*)>(
      FindMethod(kCoreModule, "UnityEngine", "Screen", "get_height", 0));
  return func != nullptr ? func(nullptr) : 0;
}

void* HaruIl2CppRuntime::Il2CppString_New(const char* str) {
  static auto func = reinterpret_cast<void* (*)(const char*, void*)>(
      FindMethod("mscorlib.dll", "System.Runtime.InteropServices", "Marshal",
          "PtrToStringAnsi", 1));
  return func != nullptr ? func(str, nullptr) : nullptr;
}

int HaruIl2CppRuntime::Il2CppString_GetLength(void* str) {
  return reinterpret_cast<ManagedString*>(str)->length;
}

char16_t* HaruIl2CppRuntime::Il2CppString_GetChars(void* str) {
  return reinterpret_cast<ManagedString*>(str)->chars;
}

}  // namespace unideskinput
