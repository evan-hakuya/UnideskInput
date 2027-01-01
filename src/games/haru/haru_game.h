#pragma once

#include "games/game.h"
#include "games/haru/haru_runtime.h"

namespace unideskinput {

class HaruGame : public Game {
 public:
  HaruGame();
  ~HaruGame() = default;
  static bool MatchesBundleId(const char* bundle_id);
  void InitializeInput() override;
  void InitializePCMode() override;

 private:
  void PatchBeforeStartup();
  void HookApplicationAwake();
  void SetupKeyTips();
  void SetupKeyInput();

  HaruIl2CppRuntime* il2cpp_;
};

}  // namespace unideskinput
