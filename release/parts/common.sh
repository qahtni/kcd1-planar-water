UAL_SHA=@UAL_SHA@   # install/version.dll
@KCD_COMMON@
@KCD_STEPS@
compiler_of_game() {  # Microsoft's d3dcompiler_47.dll that comes with the game (Bin/Win64Shared)
  find -L "$(dirname "$B")" -mindepth 2 -maxdepth 2 -ipath '*/Win64Shared/d3dcompiler_47.dll' 2>/dev/null | head -n 1
}
