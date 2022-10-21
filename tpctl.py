import json
import subprocess
import sys
import time
import typing as t
from pathlib import Path


AUTOSTART_DESKTOP_ENTRY: str = """[Desktop Entry]
Name=ThinkPad Fan Control
Type=Application
Exec=tpctl start
X-GNOME-Autostart-enabled=true
NoDisplay=false
Hidden=false
Comment=No description
X-GNOME-Autostart-Delay=20
"""


SYSTEMD_SERVICE: str = """[Unit]
Description=Reload ThinkPad ACPI Kernel Module
After=network.target

[Service]
Type=oneshot
ExecStart=/bin/bash -c 'modprobe -r thinkpad_acpi && modprobe thinkpad_acpi'
RemainAfterExit=true
User=root

[Install]
WantedBy=multi-user.target
"""


DEFAULT_CONFIG: t.List[t.List[int]] = [
    [1, 0, 31],
    [3, 30, 41],
    [5, 40, 56],
    [127, 55, 512],
]


GREEN = "\033[1;32m"
YELLOW = "\033[1;33m"
RESET = "\033[0m"


def config_path() -> Path:
    return Path.home() / ".tpctlconfig"


# ---------------------------------------------------------------------------
# Installation Helpers
# ---------------------------------------------------------------------------

def create_autostart_entry() -> None:
    """Create a desktop autostart entry for tpctl."""
    autostart_dir = Path.home() / ".config" / "autostart"
    autostart_dir.mkdir(parents=True, exist_ok=True)

    autostart_path = autostart_dir / "tpctl.desktop"
    autostart_path.write_text(AUTOSTART_DESKTOP_ENTRY)


def create_systemd_service() -> None:
    """Create a systemd service for reloading the ThinkPad ACPI module."""
    subprocess.run(
        ["sudo", "tee", "/etc/systemd/system/tpctl.service"],
        input=SYSTEMD_SERVICE,
        text=True,
        stdout=subprocess.DEVNULL,
        check=True,
    )


def enable_and_start_service() -> None:
    """Enable and start the tpctl systemd service."""
    subprocess.run(
        ["sudo", "systemctl", "daemon-reload"],
        check=True,
    )
    subprocess.run(
        ["sudo", "systemctl", "enable", "--now", "tpctl"],
        check=True,
    )


def configure_thinkpad_acpi() -> None:
    """Enable manual fan control through thinkpad_acpi."""
    subprocess.run(
        ["sudo", "tee", "/etc/modprobe.d/thinkpad_acpi.conf"],
        input="options thinkpad_acpi fan_control=1\n",
        text=True,
        stdout=subprocess.DEVNULL,
        check=True,
    )


def install_dependencies() -> None:
    """Install required system dependencies."""
    subprocess.run(
        ["sudo", "apt", "install", "-y", "lm-sensors"],
        check=True,
    )


def create_default_config() -> None:
    """Create ~/.tpctlconfig if it does not already exist."""
    path = config_path()
    if not path.exists():
        path.write_text(json.dumps(DEFAULT_CONFIG))


def prompt_restart() -> None:
    """Ask user whether to restart the system."""
    answer = input(f"{YELLOW}\nSystem restart is required. Restart now? (y/n): {RESET}").strip().lower()

    if answer == "y":
        subprocess.run(["sudo", "reboot"], check=False)
    else:
        print("Restart skipped.")


def install_tpctl() -> None:
    """Run full installation flow."""
    install_dependencies()
    configure_thinkpad_acpi()
    create_systemd_service()
    enable_and_start_service()
    create_autostart_entry()
    create_default_config()

    print(f"{GREEN}\nInstallation is complete.{RESET}")
    print(f"{GREEN}Default configuration saved to {config_path()}{RESET}")

    prompt_restart()


# ---------------------------------------------------------------------------
# Fan Control Logic
# ---------------------------------------------------------------------------

def read_cpu_temperature() -> float:
    """
    Read the current CPU temperature.

    Returns:
        CPU temperature in Celsius.
    """
    with open("/sys/class/thermal/thermal_zone0/temp", "r") as temp_file:
        return int(temp_file.read().strip()) / 1000.0


def load_fan_config() -> t.List[t.List[int]]:
    """
    Load fan configuration from ~/.tpctlconfig.

    Returns:
        List of fan configuration rules.
    """
    path = config_path()

    if not path.exists():
        return DEFAULT_CONFIG

    try:
        with open(path, "r") as config_file:
            config_data = json.load(config_file)

        if not config_data:
            return DEFAULT_CONFIG

        return config_data
    except (json.JSONDecodeError, OSError, TypeError, ValueError):
        return DEFAULT_CONFIG


def apply_fan_level(fan_level: int) -> None:
    """Apply the requested fan level."""
    subprocess.run(
        f"echo 'level {fan_level}' | sudo tee /proc/acpi/ibm/fan",
        shell=True,
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
    )


def run_fan_controller(fan_config: t.List[t.List[int]]) -> None:
    """Execute fan control based on CPU temperature."""
    cpu_temperature = read_cpu_temperature()

    for fan_level, min_temp, max_temp in fan_config:
        if min_temp <= cpu_temperature <= max_temp:
            apply_fan_level(fan_level)
            break


# ---------------------------------------------------------------------------
# CLI Entry Point
# ---------------------------------------------------------------------------

def main() -> None:
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <start|install>")
        sys.exit(1)

    command = sys.argv[1]

    if command == "install":
        install_tpctl()

    elif command == "start":
        fan_config = load_fan_config()

        while True:
            run_fan_controller(fan_config)
            time.sleep(5)

    else:
        print(f"Unknown command: {command}")
        sys.exit(1)


if __name__ == "__main__":
    main()
