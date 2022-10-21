# tpctl: ThinkPad Fan Control

## Installation

Download `tpctl` from the project releases:

```bash
wget https://github.com/joumaico/tpctl/releases/download/v1.0.0/tpctl
```

Move the executable to `/usr/bin`:

```bash
sudo cp tpctl /usr/bin/tpctl
```

Make it executable:

```bash
sudo chmod +x /usr/bin/tpctl
```

Run the installer:

```bash
tpctl install
```

## Configuration

Config file location:

```text
~/.tpctlconfig
```

Default content:

```text
[[1, 0, 31], [3, 30, 41], [5, 40, 56], [127, 55, 512]]
```

Each inner list defines one rule:

```text
[fan_level, min_temp, max_temp]
```

Fan Levels:

```
1, 2, 3, 4, 5, 6, 7, 127 (maximum fan speed)
```

Overlaps:

- `30` to `31` matches both the first and second rules
- `40` to `41` matches both the second and third rules
- `55` to `56` matches both the third and fourth rules
