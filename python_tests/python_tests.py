import serial
import time
import csv
import os
import re
from datetime import datetime

PORT = "COM5"      # Change this if your STM32 COM port is different
BAUD = 115200
TIMEOUT = 2

results = []


def read_line_response(ser):
    start_time = time.time()

    while time.time() - start_time < TIMEOUT:
        line = ser.readline().decode(errors="ignore").strip()

        if not line:
            continue

        if line == "READY":
            continue

        return line

    return ""


def send_command(ser, command):
    ser.write((command + "\r\n").encode("utf-8"))
    ser.flush()
    time.sleep(0.05)
    return read_line_response(ser)


def run_test(ser, test_name, command, expected_text):
    actual = send_command(ser, command)
    passed = expected_text in actual

    result = "PASS" if passed else "FAIL"
    print(f"[{result}] {test_name}")

    if not passed:
        print(f"  Command : {command}")
        print(f"  Expected: {expected_text}")
        print(f"  Actual  : {actual}")

    results.append({
        "time": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
        "test": test_name,
        "command": command,
        "expected": expected_text,
        "actual": actual,
        "result": result
    })

    return actual


def run_custom_test(test_name, actual, passed, expected_text):
    result = "PASS" if passed else "FAIL"
    print(f"[{result}] {test_name}")

    if not passed:
        print(f"  Expected: {expected_text}")
        print(f"  Actual  : {actual}")

    results.append({
        "time": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
        "test": test_name,
        "command": "CUSTOM",
        "expected": expected_text,
        "actual": actual,
        "result": result
    })


def parse_counters(text):
    match = re.search(r"CTRL=(\d+);SENSOR=(\d+);COMM=(\d+)", text)

    if not match:
        return None

    return {
        "CTRL": int(match.group(1)),
        "SENSOR": int(match.group(2)),
        "COMM": int(match.group(3)),
    }


def save_report():
    os.makedirs("reports", exist_ok=True)

    filename = "reports/hil_test_report.csv"

    with open(filename, "w", newline="") as file:
        writer = csv.DictWriter(
            file,
            fieldnames=["time", "test", "command", "expected", "actual", "result"]
        )
        writer.writeheader()
        writer.writerows(results)

    print(f"\nReport saved: {filename}")


def main():
    print("Starting STM32 Runtime Supervisor + PWM HIL Validation")
    print(f"Opening port {PORT} at {BAUD} baud\n")

    with serial.Serial(PORT, BAUD, timeout=TIMEOUT) as ser:
        time.sleep(2)
        ser.reset_input_buffer()

        # -----------------------------
        # Basic communication/state tests
        # -----------------------------
        run_test(
            ser,
            "Precondition Reset Fault",
            "RESET_FAULT",
            "OK;STATE=NORMAL;FAULT=NONE"
        )

        run_test(
            ser,
            "Ping Test",
            "PING",
            "PONG"
        )

        run_test(
            ser,
            "Initial Status Test",
            "STATUS",
            "STATE=NORMAL;FAULT=NONE"
        )

        # -----------------------------
        # Runtime counter supervision test
        # -----------------------------
        c1_text = send_command(ser, "GET_COUNTERS")
        time.sleep(1.2)
        c2_text = send_command(ser, "GET_COUNTERS")

        c1 = parse_counters(c1_text)
        c2 = parse_counters(c2_text)

        counters_passed = (
            c1 is not None and c2 is not None and
            c2["CTRL"] > c1["CTRL"] and
            c2["SENSOR"] > c1["SENSOR"] and
            c2["COMM"] > c1["COMM"]
        )

        run_custom_test(
            "Runtime Counters Increasing Test",
            f"Before={c1_text}; After={c2_text}",
            counters_passed,
            "CTRL/SENSOR/COMM counters should increase over time"
        )

        # -----------------------------
        # PWM control tests in NORMAL state
        # -----------------------------
        run_test(
            ser,
            "Set PWM 50 in Normal State",
            "SET_PWM 50",
            "OK;PWM_DUTY=50"
        )

        run_test(
            ser,
            "Verify PWM 50",
            "GET_PWM",
            "PWM_DUTY=50"
        )

        run_test(
            ser,
            "Set PWM Range Error",
            "SET_PWM 150",
            "ERROR=PWM_RANGE"
        )

        run_test(
            ser,
            "Set PWM Format Error",
            "SET_PWM",
            "ERROR=PWM_FORMAT"
        )

        # -----------------------------
        # Sensor timeout fault test
        # -----------------------------
        run_test(
            ser,
            "Sensor Task Disable Command",
            "DISABLE_SENSOR",
            "OK;SENSOR_TASK=DISABLED"
        )

        time.sleep(2.5)

        run_test(
            ser,
            "Sensor Timeout Detection Test",
            "STATUS",
            "STATE=FAULT_LOCKOUT;FAULT=SENSOR_TIMEOUT"
        )

        run_test(
            ser,
            "PWM Forced to Zero During Sensor Fault",
            "GET_PWM",
            "PWM_DUTY=0"
        )

        run_test(
            ser,
            "PWM Command Blocked During Fault",
            "SET_PWM 70",
            "ERROR=FAULT_LOCKOUT;PWM_DUTY=0"
        )

        run_test(
            ser,
            "Safety Output ON During Sensor Fault",
            "GET_OUTPUT",
            "SAFETY_OUTPUT=ON"
        )

        run_test(
            ser,
            "Fault Log Sensor Timeout Test",
            "GET_FAULT_LOG",
            "LAST_FAULT=SENSOR_TIMEOUT"
        )

        run_test(
            ser,
            "Recovery From Sensor Fault",
            "RESET_FAULT",
            "OK;STATE=NORMAL;FAULT=NONE"
        )

        run_test(
            ser,
            "PWM Reset to Zero After Recovery",
            "GET_PWM",
            "PWM_DUTY=0"
        )

        run_test(
            ser,
            "Safety Output OFF After Recovery",
            "GET_OUTPUT",
            "SAFETY_OUTPUT=OFF"
        )

        run_test(
            ser,
            "Set PWM 70 After Recovery",
            "SET_PWM 70",
            "OK;PWM_DUTY=70"
        )

        run_test(
            ser,
            "Verify PWM 70 After Recovery",
            "GET_PWM",
            "PWM_DUTY=70"
        )

        # -----------------------------
        # Communication timeout fault test
        # -----------------------------
        run_test(
            ser,
            "Precondition Reset Before Comm Fault",
            "RESET_FAULT",
            "OK;STATE=NORMAL;FAULT=NONE"
        )

        run_test(
            ser,
            "Set PWM 40 Before Comm Fault",
            "SET_PWM 40",
            "OK;PWM_DUTY=40"
        )

        run_test(
            ser,
            "Comm Task Disable Command",
            "DISABLE_COMM",
            "OK;COMM_TASK=DISABLED"
        )

        time.sleep(3.5)

        run_test(
            ser,
            "Comm Timeout Detection Test",
            "STATUS",
            "STATE=FAULT_LOCKOUT;FAULT=COMM_TIMEOUT"
        )

        run_test(
            ser,
            "PWM Forced to Zero During Comm Fault",
            "GET_PWM",
            "PWM_DUTY=0"
        )

        run_test(
            ser,
            "Fault Log Comm Timeout Test",
            "GET_FAULT_LOG",
            "LAST_FAULT=COMM_TIMEOUT"
        )

        run_test(
            ser,
            "Recovery From Comm Fault",
            "RESET_FAULT",
            "OK;STATE=NORMAL;FAULT=NONE"
        )

        # -----------------------------
        # Deadline fault injection test
        # -----------------------------
        run_test(
            ser,
            "Set PWM 60 Before Deadline Fault",
            "SET_PWM 60",
            "OK;PWM_DUTY=60"
        )

        run_test(
            ser,
            "Deadline Fault Injection Test",
            "INJECT_DEADLINE",
            "FAULT_SET=DEADLINE_MISS;STATE=FAULT_LOCKOUT"
        )

        run_test(
            ser,
            "PWM Forced to Zero During Deadline Fault",
            "GET_PWM",
            "PWM_DUTY=0"
        )

        run_test(
            ser,
            "Fault Log Deadline Test",
            "GET_FAULT_LOG",
            "LAST_FAULT=DEADLINE_MISS"
        )

        run_test(
            ser,
            "Recovery From Deadline Fault",
            "RESET_FAULT",
            "OK;STATE=NORMAL;FAULT=NONE"
        )

        # -----------------------------
        # Invalid command test
        # -----------------------------
        run_test(
            ser,
            "Invalid Command Test",
            "BAD_COMMAND",
            "ERROR=INVALID_COMMAND"
        )

    total = len(results)
    passed = sum(1 for r in results if r["result"] == "PASS")
    failed = total - passed

    print("\n===== HIL TEST SUMMARY =====")
    print(f"Total Tests : {total}")
    print(f"Passed      : {passed}")
    print(f"Failed      : {failed}")
    print(f"Pass Rate   : {(passed / total) * 100:.1f}%")

    save_report()


if __name__ == "__main__":
    main()