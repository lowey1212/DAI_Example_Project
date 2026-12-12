# Data Asset Inventory (DAI) Example Project

> [!IMPORTANT]
> **You must already have the Data Asset Inventory (DAI) plugin for Unreal Engine 5.8.** This repository contains the example project only. The DAI plugin is supplied separately, and the project will not build or run without it.

![Data Asset Inventory knight surrounded by inventory icons](docs/dai-splash.webp)

This Unreal Engine 5.8 reference project shows how to use DAI for inventory, equipment, shops, gameplay abilities and UI. Use it alongside the [Data Asset Inventory Documentation (DAID)](https://sites.google.com/view/data-asset-inventory/data-asset-inventory-dai).

## What you need

- **Unreal Engine 5.8** and the matching **DAI** plugin.
- **DAI_MagGrab**, **DAI_PerfMngr** and **DAI_Spawner** for the example assets that reference them. Install the UE 5.8 versions to use the full demo.
- On Windows, **Visual Studio with the Game development with C++ workload** to build the project's C++ modules. The [included Visual Studio configuration](DAI_Example/.vsconfig) lists the components used by the project.

## Open the example

1. Clone this repository or use **Code → Download ZIP** and extract it.
2. Install your UE 5.8 plugin copies before opening the project. For a project-local install, put each plugin in its own folder under `DAI_Example/Plugins/`. For example, the core plugin descriptor should be at `DAI_Example/Plugins/DAI/DAI.uplugin`.
3. Open [`DAI_Example.uproject`](DAI_Example/DAI_Example.uproject) with Unreal Engine 5.8. If Unreal prompts you to rebuild missing modules, let it build them. On Windows, you can also generate the Visual Studio project files and build the **Development Editor** configuration for **Win64**.
4. When the editor opens, load `L_DefaultLevel` under `Content/DAIExamples/Levels` if it isn't already open, then press **Play**.

If Unreal reports a missing DAI module or plugin, check the plugin folder and UE version before continuing. Disabling DAI will leave the example's C++ modules and assets without their dependencies.

## Documentation

- [Learning the Basics](https://sites.google.com/view/data-asset-inventory/data-asset-inventory-dai/learning-the-basics) introduces the DAI systems.
- [Installation and Project Configuration](https://sites.google.com/view/data-asset-inventory/installation-and-project-configuration) covers installing DAI in your own project.
