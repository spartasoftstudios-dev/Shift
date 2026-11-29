<p align="center">
  <img src="docs/media/the-long-shift.jpg" alt="The Long Shift — a close-up of modern buildings, paved streets, and city services with the complete game interface visible" width="100%">
</p>

# The Long Shift

**Build a village. Shape the ages.**

A single-player city-building **prototype concept**, created for **Game Off 2026** by SpartaSoft Studios. Guide one settlement from a modest medieval village through the Industrial Revolution and into a modern city, balancing the needs of its people with the demands of growth.

[Game Off 2026 entry](https://itch.io/jam/game-off-2026/rate/5457962) · [itch.io project page](https://spartasoftstudios.itch.io/the-long-shift) · [Report an issue](https://github.com/spartasoftstudios-dev/Shift/issues/new?template=bug_report.md)

> **Development status:** This repository contains the source for an experimental game-jam prototype. Features, presentation, progression, and balance are works in progress. It is not a finished commercial release.

## Welcome to your next hometown

Start with cottages, dirt lanes, wells, and the everyday work of feeding a village. Connect farms to mills, bakehouses to markets, and households to the services they need. As the settlement grows, new era charters open the way to different buildings, infrastructure, and civic responsibilities.

The Long Shift pairs a bright miniature world with connected city-management systems. A new neighbourhood needs more than a road: it needs jobs, supplies, services, and a budget that can support it. Resident petitions and regional trade bring those choices back to the people and businesses who depend on your plans.

## One settlement, three eras

<p align="center">
  <img src="docs/media/three-eras.gif" alt="Close-up architecture comparison across Medieval, Industrial Revolution, and Modern eras, with the complete game UI visible" width="960">
</p>

*The same neighbourhood, seen up close as its architecture changes. All gameplay images retain the complete in-game UI. GIFs alternate prepared development screenshots; they are not real-time gameplay recordings.*

| Era | Homes and local economy | Services and infrastructure |
| --- | --- | --- |
| **Medieval** | Cottages, grain farms, mills, bakehouses, markets, butchers, clothiers, tanneries, and smithies | Wells, granaries, town halls, churches, infirmaries, fire watches, and the Founders' Monument |
| **Industrial Revolution** | Residential lots, brick terraces, shops, workshops, and brickworks alongside established village trades | Paved roads, power plants, pumps, clinics, fire stations, schools, libraries, waste transfer stations, road trade depots, rail freight terminals, and river shipyards |
| **Modern** | Family homes, townhomes, apartments, shops, offices, and industrial workplaces | Police stations, hospitals, colleges, museums, recycling centres, bus stops, passenger stations, riverfront market grounds, and hotels, alongside earlier services and freight networks |

### Explore the buildings up close

Each era has matching daylight and night captures. Open a gallery to see individual buildings at full resolution, then explore the surrounding neighbourhood.

<details>
<summary><strong>Medieval — cottages, markets, and village trades · day &amp; night</strong></summary>

![Close-up Medieval buildings in daylight and after dark, with the complete game UI](docs/media/medieval-day-night.gif)

**Buildings up close — daylight**

![Medieval cottages, market stalls, wells, mills, and farms seen up close in daylight with the complete game UI](docs/media/medieval.jpg)

**Buildings up close — after dark**

![The same Medieval streets after dark, with lit windows and the complete game UI](docs/media/medieval-night.jpg)

**Around the neighbourhood**

![A closer view of a larger Medieval neighbourhood in daylight, with the complete game UI](docs/media/medieval-neighbourhood-day.jpg)

![The Medieval neighbourhood at night, with the complete game UI](docs/media/medieval-neighbourhood-night.jpg)

</details>

<details>
<summary><strong>Industrial Revolution — brick terraces, workshops, and utilities · day &amp; night</strong></summary>

![Close-up Industrial buildings in daylight and after dark, with the complete game UI](docs/media/industrial-day-night.gif)

**Buildings up close — daylight**

![Industrial brick terraces, workshops, civic buildings, and utilities seen up close in daylight with the complete game UI](docs/media/industrial.jpg)

**Buildings up close — after dark**

![The same Industrial streets after dark, with lit windows and the complete game UI](docs/media/industrial-night.jpg)

**Around the neighbourhood**

![A closer view of a larger Industrial neighbourhood in daylight, with the complete game UI](docs/media/industrial-neighbourhood-day.jpg)

![The Industrial neighbourhood at night, with the complete game UI](docs/media/industrial-neighbourhood-night.jpg)

</details>

<details>
<summary><strong>Modern — taller buildings, paved streets, and city services · day &amp; night</strong></summary>

![Close-up Modern buildings in daylight and after dark, with the complete game UI](docs/media/modern-day-night.gif)

**Buildings up close — daylight**

![Modern buildings, shops, paved streets, parks, and city services seen up close in daylight with the complete game UI](docs/media/modern.jpg)

**Buildings up close — after dark**

![The same Modern streets after dark, with illuminated towers and the complete game UI](docs/media/modern-night.jpg)

**Around the neighbourhood**

![A closer view of a larger Modern neighbourhood in daylight, with the complete game UI](docs/media/modern-neighbourhood-day.jpg)

![The Modern neighbourhood at night, with the complete game UI](docs/media/modern-neighbourhood-night.jpg)

</details>

## What you manage

- **Neighbourhoods and growth.** Lay roads, plan housing, establish shops and workplaces, and shape the character of your settlement with parks, landscaping, and architecture choices.
- **Local production.** Connect supply chains such as grain → flour → bread, with goods moving between farms, workshops, markets, and households.
- **Petitions and civic decisions.** Respond to requests about water access, workplace safety, factory emissions, and other local concerns. Weigh the cost of action against competing priorities in the city budget.
- **Regional trading.** Import materials and export goods through road depots, rail freight terminals, and river shipyards. Manage stocks and freight choices; border utility connections also support power and water exchange.
- **Services and wellbeing.** Balance taxes and spending with education, healthcare, fire coverage, waste collection, pollution, and residents' approval.
- **Transport and city life.** Develop streets, freight links, and public transport as your city advances. Inspect needs through reports and map overlays, adjust simulation speed, and watch the day-night cycle.

## Run the project from source

| Project detail | Value |
| --- | --- |
| Engine association | Unreal Engine **5.8** |
| Project | `Shift.uproject` |
| Runtime module | `CityPrototype` — C++ with Slate UI |
| Build targets | `ShiftEditor` and `Shift` |
| Setup documented here | Windows with Visual Studio C++ tools |

### Prerequisites

- Unreal Engine 5.8 with the matching C++ build toolchain.
- Visual Studio with **Game development with C++** and a Windows SDK. The checked-in [`.vsconfig`](.vsconfig) records the project's Visual Studio components.
- Git and enough disk space for the project, engine, generated build files, and shader cache.

### Open and play

1. Clone the repository:

   ```powershell
   git clone https://github.com/spartasoftstudios-dev/Shift.git
   cd Shift
   ```

2. Generate Visual Studio project files for `Shift.uproject` using Unreal Engine's project-file integration.
3. Open the generated solution and build **ShiftEditor**, **Development Editor**, **Win64**.
4. Open `Shift.uproject` in Unreal Editor. The configured startup map is `/Game/Maps/CityWorkshop`.
5. Use **Play** to begin a session.

The first build and shader compilation can take some time. This is a source checkout; it does not include a prebuilt executable. Other platforms have not been validated by these setup instructions.

<details>
<summary><strong>Optional command-line editor build</strong></summary>

From the repository root, adjust the engine location to match your installation:

```powershell
$engineRoot = 'C:\Program Files\Epic Games\UE_5.8'
$projectPath = Join-Path (Get-Location) 'Shift.uproject'
& "$engineRoot\Engine\Build\BatchFiles\Build.bat" ShiftEditor Win64 Development "-Project=$projectPath" -WaitMutex
```

</details>

## Controls at a glance

| Action | Input |
| --- | --- |
| Pan the camera | **W A S D** or middle-mouse drag |
| Zoom | Mouse wheel |
| Rotate the camera | **Q / E** or right-mouse drag |
| Place or paint with the selected tool | Left click or drag |
| Pause / resume | **Space** |
| Decrease / increase simulation speed | **[ / ]** |
| Save / load city | **F5 / F9** |
| Reset camera | **Home** |
| Dismiss panels | **Escape** |
| Power / water / land-value overlays | **P / V / L** |
| Pollution / traffic / waste overlays | **J / T / G** |

The in-game toolbar provides building tools, inspection, advisors, and city services. Controls and UI may evolve during development.

## Working with the repository

```text
Shift.uproject                 Unreal Engine project descriptor
Source/CityPrototype/          Simulation, input, rendering, UI, and automation tests
Config/                       Project, engine, input, and scalability settings
Content/                      Unreal maps and game assets
ArtSource/                    Asset source material and production scripts
Playtests/                    Development playtest material and prepared scenarios
docs/media/                   README screenshots and animated showcase
```

### Existing automation tests

The project includes Unreal automation tests under `Source/CityPrototype/Private/Tests`, covering areas such as utilities, economy, housing, services, trade, transit, traffic, and save behaviour.

After building the editor target, open Unreal Editor's **Session Frontend → Automation** tab, filter for **`CityPrototype`**, and run the relevant tests. Test availability depends on the editor build. This README does not claim a passing build or test run for the current revision.

### Feedback and contributions

Playtest observations and focused bug reports are welcome through [GitHub Issues](https://github.com/spartasoftstudios-dev/Shift/issues). Include your engine version, steps to reproduce, expected and observed behaviour, and a screenshot or relevant log excerpt where possible.

For larger changes, open an issue to discuss the idea first. Keep pull requests focused and describe any build or playtest checks performed. This prototype's mechanics and scope remain experimental; the feature overview is a description of the concept and current systems, not a release commitment.

## Credits and project notes

**The Long Shift** — SpartaSoft Studios. Created for [Game Off 2026](https://itch.io/jam/game-off-2026/rate/5457962), built with Unreal Engine.

The jam submission discloses some AI assistance with programming and art, graphics, or animation. Project-page writing has also used AI assistance. The images in this README are development captures of the game with its interface visible.

No project license file is currently included in this repository. Please contact SpartaSoft Studios before reusing or redistributing project code or assets. Engine and third-party materials remain subject to their respective terms.
