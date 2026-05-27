# Embedded-Runtime-Supervisor-with-Python-HIL-Validation
Embedded runtime safety supervisor with Python HIL fault-injection testing, UART diagnostics, task monitoring, PWM safety lockout, and automated test reports.


This project implements an embedded **Runtime Safety Supervisor** with a Python-based **Hardware-in-the-Loop (HIL) validation framework**. The firmware runs on real microcontroller hardware and exposes a UART command interface that allows a Python test runner to validate runtime behavior, inject faults, verify safety responses, and generate automated test reports.

The project demonstrates how embedded firmware can monitor its own runtime health, detect task failures, enter a safe lockout state, disable unsafe outputs, log fault conditions, and recover through a controlled command flow.

---

## Project Overview

The firmware simulates a small embedded control system with three periodic runtime services:

- **Control task**
- **Sensor task**
- **Communication task**

A runtime supervisor monitors these services using counters and timeout checks. If a task stops updating or a deadline fault is injected, the firmware transitions into a fault-lockout state and forces the simulated PWM output to a safe value.

A Python HIL test runner communicates with the board over UART and automatically validates:

- firmware communication
- runtime counters
- sensor timeout detection
- communication timeout detection
- deadline fault injection
- fault logging
- safety GPIO output
- PWM output lockout
- recovery behavior
- invalid command handling
- CSV report generation

---

## Key Features

- UART-based diagnostic command interface
- Runtime task counters for control, sensor, and communication services
- Automatic sensor timeout detection
- Automatic communication timeout detection
- Deadline fault injection
- Fault-lockout state machine
- Safety GPIO output
- Simulated PWM actuator output
- PWM forced to zero during fault conditions
- Fault log query support
- Controlled recovery using `RESET_FAULT`
- Python-based HIL validation using PySerial
- Automated pass/fail test execution
- CSV test report generation

---

## System Architecture

```text
+-----------------------------+
| Python HIL Test Runner      |
| - Sends UART commands       |
| - Injects faults            |
| - Verifies responses        |
| - Generates CSV report      |
+-------------+---------------+
              |
              | UART
              |
+-------------v---------------+
| Embedded Firmware Target    |
| - Runtime supervisor        |
| - Task counters             |
| - Fault manager             |
| - Safety state machine      |
| - PWM safety output logic   |
| - UART command parser       |
+-------------+---------------+
              |
              v
+-----------------------------+
| Hardware Outputs            |
| - Safety GPIO / LED         |
| - Simulated PWM duty output |
+-----------------------------+
