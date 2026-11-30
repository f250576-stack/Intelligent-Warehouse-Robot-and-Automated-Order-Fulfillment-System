# Intelligent Warehouse Management System

A menu-driven C++ console application developed for the **CL2001 Data Structures Project**. It integrates warehouse locations, inventory, customer orders, robot assignment, delivery execution, charging, and operation history in one system.

## Project team

| Team member | Contribution |
|---|---|
| Zainab | Project development |
| Naima | Project development |
| Maryam | Project development |

> Update the contribution descriptions above to reflect the work each member actually completed before publishing.

## Contents

- [Overview](#overview)
- [Modules and features](#modules-and-features)
- [Data structures used](#data-structures-used)
- [Requirements](#requirements)
- [Run the project](#run-the-project)
  - [Using Visual Studio 2022](#using-visual-studio-2022)
  - [Using g](#using-g)
- [Sample data files](#sample-data-files)
- [Example workflow](#example-workflow)
- [Input format](#input-format)
- [Project structure](#project-structure)
- [Testing checklist](#testing-checklist)
- [Limitations and notes](#limitations-and-notes)
- [Contributors](#contributors)

## Overview

The system simulates the main operations of an intelligent warehouse. Users can manage warehouse locations and pathways, search product stock, process customer orders, manage a robot fleet, generate picking plans, execute deliveries, monitor charging stations, and review or undo supported operations.

The application is **interactive through a text-based menu**. It is not a web application or a graphical user interface.

## Modules and features

| Module | Name | Main functionality |
|---|---|---|
| 1 | Warehouse Layout and Pathway Management | Add and display locations, manage pathways, check connectivity with BFS, and find shortest routes with Dijkstra's algorithm |
| 2 | Product Inventory and Storage Racks | Add, delete, and search products; manage rack stock; view low-stock items |
| 3 | Customer Order Management | Create and search orders, maintain a pending-order queue, cancel orders, and view order statuses |
| 4 | Robot Fleet Management | Register and search robots, view availability, update battery, assign tasks, and manage maintenance |
| 5 | Robot Assignment and Picking Plan Generation | Select eligible pending orders, check stock and robot capability, calculate routes, and reserve stock |
| 6 | Order Picking and Delivery Execution | Validate and execute trips, update stock and robot state, and update order status |
| 7 | Robot Battery and Charging Management | View charging stations, find reachable stations, manage charging requests and queues |
| 8 | Operation History and Undo | Review operation history and undo supported recent operations |

## Data structures used

The implementation uses manually managed structures and pointers rather than STL container classes.

- **Graph (adjacency lists):** represents warehouse locations and pathways.
- **Breadth-First Search (BFS):** checks whether two locations are connected through open pathways.
- **Dijkstra's algorithm:** finds a shortest open route between locations.
- **AVL tree:** stores products and keeps product lookup balanced.
- **Linked lists:** store rack stock, reservations, robots, and other records.
- **Queue:** maintains pending customer orders in arrival order.
- **Stack:** stores supported operation history for undo.
- **Inheritance and polymorphism:** represent Picker, Carrier, and HeavyDuty robot types.

## Requirements

- Windows is recommended for the included Visual Studio 2022 workflow.
- Visual Studio 2022 with the **Desktop development with C++** workload, or a C++ compiler such as g++.
- C++11-compatible compiler.
- Keep the executable's working directory together with the `.txt` data files.

## Run the project

### Using Visual Studio 2022

1. Download this repository using **Code → Download ZIP**, then extract it.
2. Open Visual Studio 2022.
3. Select **Create a new project**.
4. Choose **Console App** (C++) and create the project.
5. Replace the generated `.cpp` source with `warehouse_system.cpp` from this repository. Make sure there is only one active `main()` in the project.
6. Copy all eight `.txt` data files from this repository into the project directory:
   - `locations.txt`
   - `pathways.txt`
   - `products.txt`
   - `racks.txt`
   - `inventory.txt`
   - `robots.txt`
   - `chargers.txt`
   - `orders.txt`
7. In Solution Explorer, right-click the project and select **Properties**.
8. Open **Configuration Properties → Debugging** and set **Working Directory** to `$(ProjectDir)`. This makes the program find the data files in the project folder.
9. Select **Build → Build Solution**.
10. Run with **Ctrl + F5**.

If the program cannot find `locations.txt`, it offers to create the sample data files. Enter `1` to generate them in the current working directory. If you already copied the sample files, the program loads them directly.

### Using g++

Open a terminal in the repository folder and run:

```bash
g++ -std=c++11 -Wall -Wextra -pedantic warehouse_system.cpp -o warehouse_system
```

On Windows PowerShell:

```powershell
.\warehouse_system.exe
```

On Linux/macOS:

```bash
./warehouse_system
```

The source was compile-checked with `g++ -std=c++11 -Wall -Wextra -pedantic`.

## Sample data files

The repository includes a small sample warehouse dataset:

| File | Purpose |
|---|---|
| `locations.txt` | Warehouse location IDs, types, and names |
| `pathways.txt` | Connections, distances, and pathway status |
| `products.txt` | Product details and reorder levels |
| `racks.txt` | Rack-to-location mapping |
| `inventory.txt` | Product quantities stored in racks |
| `robots.txt` | Robot types, locations, battery, and capacity |
| `chargers.txt` | Charging station locations and slot counts |
| `orders.txt` | Customer orders and their requested products |

The program reads these files from its **current working directory**. Keep all eight files together. Do not rename their columns or IDs unless you also update the program's input handling.

## Example workflow

A quick demonstration using the included sample dataset:

1. Start the program and wait for the main menu.
2. Select **1** to open Warehouse Layout and Pathway Management.
3. Select **1** to display locations and connections.
4. Select **9** to find a shortest route; enter `L01` as the start and `L05` as the destination.
5. Return to the main menu with `0`.
6. Select **2**, then **3**, and search for product `P101`.
7. Return to the main menu, select **3**, then **4** to display the pending order queue.
8. Select **4**, then **3** to display the robot fleet.
9. Select **5**, then **1** to plan the oldest eligible pending order. Follow the program's prompts to confirm the plan and optionally execute it.
10. Select **9**, then **5** to view all orders and their current statuses.
11. Select **0** at the main menu to exit.

The exact robot selected, route, plan details, and order status depend on the data and the system state at runtime.

## Input format

The application uses comma-separated text files. The first row may contain a header. IDs must follow the formats expected by the program, such as `L01`, `P101`, `RK01`, `RB01`, `C01`, `O101`, and `CU01`.

For order records, the first two fields are the order ID and customer ID. Remaining fields are product ID and quantity pairs, for example:

```text
O101,CU01,P101,10,P102,5
```

## Project structure

```text
Intelligent-Warehouse-Management-System/
│
├── warehouse_system.cpp
├── locations.txt
├── pathways.txt
├── products.txt
├── racks.txt
├── inventory.txt
├── robots.txt
├── chargers.txt
├── orders.txt
├── README.md
├── CONTRIBUTORS.md
├── TESTING.md
└── .gitignore
```

## Testing checklist

See [TESTING.md](TESTING.md) for a practical manual test checklist covering the main modules.

## Limitations and notes

- This is a console-based academic project; it does not provide a web dashboard or graphical interface.
- Data is loaded from text files in the current working directory.
- Keep the sample data files beside the working directory used to launch the program.
- The `system("pause")` call is intended for Windows command prompts. On non-Windows systems, the program may print a shell message when exiting; this does not affect the main menu logic.
- Review and agree on a license with all team members before adding an open-source license.

## Contributors

Developed by **Zainab, Naima, and Maryam** for the CL2001 Data Structures Project.

---

If you find an issue, please open a GitHub Issue with the steps to reproduce it and the input data used.
