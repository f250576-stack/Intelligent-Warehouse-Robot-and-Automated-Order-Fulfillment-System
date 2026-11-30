# Manual Testing Checklist

Run the application from the repository directory so that it can read the sample `.txt` files.

## Startup and data loading
- [ ] Start the program with all eight sample data files present.
- [ ] Confirm that locations, pathways, products, racks, stock records, robots, charging stations, and orders load.
- [ ] Temporarily move `locations.txt` out of the working directory and confirm that the sample-data creation prompt appears. Restore the file after the test.

## Module 1 — Warehouse
- [ ] Display all locations and connections.
- [ ] Find a shortest route from `L01` to `L05`.
- [ ] Check connectivity between two valid locations.
- [ ] Try an invalid location ID and confirm that the program handles it.

## Module 2 — Inventory
- [ ] Search for product `P101`.
- [ ] Display all products.
- [ ] Display low-stock products.
- [ ] Display the rack directory.

## Module 3 — Orders
- [ ] Display the pending queue.
- [ ] Search for order `O101`.
- [ ] Display all orders.
- [ ] Check completed and partially fulfilled order reports.

## Module 4 — Robot fleet
- [ ] Display all robots.
- [ ] Display available robots.
- [ ] Search for robot `RB01`.
- [ ] Check eligibility for a sample load.

## Modules 5 and 6 — Planning and execution
- [ ] Plan the oldest eligible pending order.
- [ ] Review the generated plan before confirming.
- [ ] Confirm the plan and reserve stock.
- [ ] Execute the trip if the plan is valid.
- [ ] Confirm that stock, robot state, and order status update as expected.

## Module 7 — Charging
- [ ] Display charging stations and queues.
- [ ] Show robots needing charging.
- [ ] Check the available slots at a charging station.

## Module 8 — Undo and history
- [ ] Display the most recent operation.
- [ ] Display the full history.
- [ ] Test undo only after performing a supported reversible operation.

## Exit
- [ ] Return to the main menu and exit with option `0`.

> Record the actual result of each test before marking it complete. Do not mark a test as passed unless you ran it.
