# Unreal Zip Ties

Tie Blueprint wires together by hand, or select a cluster of nodes and let **Do the Magic for Me** route the wires into parallel lanes. Drag a mint band to move the whole bundle. The elbows follow the drag.

[Download the source plugin](https://github.com/gsimone/unreal-zipties/releases/latest) · [Watch the 30-second demo](https://github.com/gsimone/unreal-zipties/releases/latest/download/unreal-zipties.mp4) · [Blender version](https://github.com/gsimone/blender-zipties)

![Before and after routing two branches in the Strategy Player Controller Blueprint](docs/strategy.png)

*Touch Controls in Unreal Engine’s [Top Down Strategy template](https://dev.epicgames.com/documentation/en-us/unreal-engine/top-down-template-in-unreal-engine). The full selection contains 38 routed wires and 11 ties.*

## Install

This is an **editor-only C++ source plugin**, tested on Unreal Engine 5.9.0 for Windows. You'll need a C++ toolchain compatible with your engine installation.

1. Close Unreal Editor. Download `ZipTies-UE59-0.1.4.zip` from the [release](https://github.com/gsimone/unreal-zipties/releases/tag/v0.1.4) and extract it.
2. For a C++ project, put `ZipTies/` under your project's `Plugins/` directory, regenerate project files and build the Development Editor target. The descriptor should be at `Plugins/ZipTies/ZipTies.uplugin`.
3. Open the project. Check that **Blueprint Zip Ties** is enabled in **Edit → Plugins**, then open a Blueprint Event Graph.

For a Blueprint-only project, run `BuildPlugin` first. For example, in Windows Command Prompt, set `UE_ROOT` to your engine directory and adjust the paths below. Use a fresh output folder outside the source tree.

```bat
"%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin -Plugin="C:\scratch\ZipTies\ZipTies.uplugin" -Package="C:\scratch\BuiltZipTies" -TargetPlatforms=Win64
```

Copy the contents of `BuiltZipTies`, including `Binaries`, to your project's `Plugins\ZipTies\` directory.

## Controls

Keep the pointer over the graph canvas.

| Action | Shortcut |
| --- | --- |
| Tie wires manually | Hold **Ctrl + Alt** and left-drag across two or more left-to-right wires in a clear gap. |
| Do the Magic for Me | Box-select nodes at both ends of the wires, then press **Ctrl + Alt + T**. |
| Change elbow roundness | **Ctrl + Alt + Z** opens the menu. Choose Square, Medium or Soft. |
| Move a tie | Left-drag a mint band. **Esc** cancels a drag. |
| Undo / redo | **Ctrl + Z** / **Ctrl + Y** |
| Clear the graph layout | **Ctrl + Alt + Backspace** |

Frame the nodes before routing. Manual ties stay pinned during automatic routing. Isolated short wires may stay direct. After a major layout change, select the affected nodes and run the command again.

## How it works

Zip Ties extends Unreal's Kismet connection drawing policy. It draws the existing connections without inserting nodes or changing pin links. Each route is keyed by graph path and the node and pin GUIDs at both ends. The layout stays local in `Saved/ZipTies/Layout.json` under your project. Disabling the plugin restores the standard view. Another plugin that replaces the same drawing policy may take precedence.

## Tests

The routing and drag tests run independently of the Unreal editor. From the repository root with a C++17 compiler:

```sh
mkdir -p build
for name in RouterTests DragTests; do
  clang++ -std=c++17 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Werror "Tests/$name.cpp" -o "build/$name" && "build/$name" || exit 1
done
```

The routing approach draws on [Edge Routing with Ordered Bundles](https://arxiv.org/abs/1209.4227). The demo uses Epic Games’ Third Person and Top Down templates. The plugin ZIP contains source, tests and instructions.
