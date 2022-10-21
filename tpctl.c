#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <limits.h>

#define GREEN "\033[1;32m"
#define YELLOW "\033[1;33m"
#define RESET "\033[0m"

#define CONFIG_CONTENT "[[1, 0, 31], [3, 30, 41], [5, 40, 56], [127, 55, 512]]"
#define AUTOSTART_DESKTOP_ENTRY \
"[Desktop Entry]\n" \
"Name=ThinkPad Fan Control\n" \
"Type=Application\n" \
"Exec=tpctl start\n" \
"X-GNOME-Autostart-enabled=true\n" \
"NoDisplay=false\n" \
"Hidden=false\n" \
"Comment=No description\n" \
"X-GNOME-Autostart-Delay=20\n"

#define SYSTEMD_SERVICE \
"[Unit]\n" \
"Description=Reload ThinkPad ACPI Kernel Module\n" \
"After=network.target\n\n" \
"[Service]\n" \
"Type=oneshot\n" \
"ExecStart=/bin/bash -c 'modprobe -r thinkpad_acpi && modprobe thinkpad_acpi'\n" \
"RemainAfterExit=true\n" \
"User=root\n\n" \
"[Install]\n" \
"WantedBy=multi-user.target\n"

typedef struct {
    int fan_level;
    int min_temp;
    int max_temp;
} FanRule;

static int ensure_directory(const char *path) {
    char command[PATH_MAX + 32];
    snprintf(command, sizeof(command), "mkdir -p \"%s\"", path);
    return system(command);
}

static int write_file(const char *path, const char *content) {
    FILE *fp = fopen(path, "w");
    if (!fp) {
        perror(path);
        return -1;
    }

    fputs(content, fp);
    fclose(fp);
    return 0;
}

static void create_autostart_entry(void) {
    const char *home = getenv("HOME");
    if (!home) {
        fprintf(stderr, "Could not determine HOME directory.\n");
        exit(EXIT_FAILURE);
    }

    char autostart_dir[PATH_MAX];
    char autostart_path[PATH_MAX];

    snprintf(autostart_dir, sizeof(autostart_dir), "%s/.config/autostart", home);
    snprintf(autostart_path, sizeof(autostart_path), "%s/tpctl.desktop", autostart_dir);

    if (ensure_directory(autostart_dir) != 0) {
        fprintf(stderr, "Failed to create autostart directory.\n");
        exit(EXIT_FAILURE);
    }

    if (write_file(autostart_path, AUTOSTART_DESKTOP_ENTRY) != 0) {
        fprintf(stderr, "Failed to create autostart entry.\n");
        exit(EXIT_FAILURE);
    }
}

static void create_default_config(void) {
    const char *home = getenv("HOME");
    if (!home) {
        fprintf(stderr, "Could not determine HOME directory.\n");
        exit(EXIT_FAILURE);
    }

    char config_path[PATH_MAX];
    snprintf(config_path, sizeof(config_path), "%s/.tpctlconfig", home);

    if (access(config_path, F_OK) != 0) {
        if (write_file(config_path, CONFIG_CONTENT) != 0) {
            fprintf(stderr, "Failed to create default config.\n");
            exit(EXIT_FAILURE);
        }
    }
}

static void create_systemd_service(void) {
    const char *tmp_path = "/tmp/tpctl.service";
    if (write_file(tmp_path, SYSTEMD_SERVICE) != 0) {
        fprintf(stderr, "Failed to write temp systemd service file.\n");
        exit(EXIT_FAILURE);
    }

    if (system("sudo cp /tmp/tpctl.service /etc/systemd/system/tpctl.service") != 0) {
        fprintf(stderr, "Failed to install systemd service.\n");
        exit(EXIT_FAILURE);
    }
}

static void enable_and_start_service(void) {
    if (system("sudo systemctl daemon-reload && sudo systemctl enable --now tpctl") != 0) {
        fprintf(stderr, "Failed to enable/start tpctl service.\n");
        exit(EXIT_FAILURE);
    }
}

static void configure_thinkpad_acpi(void) {
    const char *tmp_path = "/tmp/thinkpad_acpi.conf";
    if (write_file(tmp_path, "options thinkpad_acpi fan_control=1\n") != 0) {
        fprintf(stderr, "Failed to write temp modprobe config.\n");
        exit(EXIT_FAILURE);
    }

    if (system("sudo cp /tmp/thinkpad_acpi.conf /etc/modprobe.d/thinkpad_acpi.conf") != 0) {
        fprintf(stderr, "Failed to configure thinkpad_acpi.\n");
        exit(EXIT_FAILURE);
    }
}

static void install_dependencies(void) {
    if (system("sudo apt install -y lm-sensors") != 0) {
        fprintf(stderr, "Failed to install dependencies.\n");
        exit(EXIT_FAILURE);
    }
}

static float read_cpu_temperature(void) {
    FILE *fp = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
    if (!fp) {
        perror("Failed to open temperature file");
        return -1.0f;
    }

    int milli_temp = 0;
    fscanf(fp, "%d", &milli_temp);
    fclose(fp);

    return milli_temp / 1000.0f;
}

/*
 * Optimization:
 * Load config once before the loop instead of re-reading every cycle.
 * This parser is simple and expects format like:
 * [[1, 0, 31], [3, 30, 41], [5, 40, 56], [127, 55, 512]]
 */
static int load_fan_config(FanRule *rules, int max_rules) {
    const char *home = getenv("HOME");
    if (!home) {
        fprintf(stderr, "Could not determine HOME directory.\n");
        return -1;
    }

    char config_path[PATH_MAX];
    snprintf(config_path, sizeof(config_path), "%s/.tpctlconfig", home);

    FILE *fp = fopen(config_path, "r");
    if (!fp) {
        perror("Failed to open config file");
        return -1;
    }

    char buffer[2048];
    size_t bytes = fread(buffer, 1, sizeof(buffer) - 1, fp);
    fclose(fp);
    buffer[bytes] = '\0';

    int count = 0;
    char *p = buffer;

    while (*p && count < max_rules) {
        int fan, min, max;
        if (sscanf(p, " [ [ %d , %d , %d ]", &fan, &min, &max) == 3 ||
            sscanf(p, " [ %d , %d , %d ]", &fan, &min, &max) == 3) {
            rules[count].fan_level = fan;
            rules[count].min_temp = min;
            rules[count].max_temp = max;
            count++;
        }

        p = strchr(p, ']');
        if (!p) break;
        p++;
        while (*p == ',' || *p == ' ' || *p == '\n' || *p == '\t')
            p++;
    }

    if (count == 0) {
        rules[0] = (FanRule){1, 0, 31};
        rules[1] = (FanRule){3, 30, 41};
        rules[2] = (FanRule){5, 40, 56};
        rules[3] = (FanRule){127, 55, 512};
        return 4;
    }

    return count;
}

static void apply_fan_level(int fan_level) {
    char command[256];
    snprintf(command, sizeof(command),
             "echo 'level %d' | sudo tee /proc/acpi/ibm/fan > /dev/null", fan_level);

    if (system(command) != 0) {
        fprintf(stderr, "Failed to set fan level %d\n", fan_level);
    }
}

static void run_fan_controller(FanRule *rules, int rule_count) {
    float cpu_temperature = read_cpu_temperature();
    if (cpu_temperature < 0.0f) {
        return;
    }

    for (int i = 0; i < rule_count; i++) {
        if (cpu_temperature >= rules[i].min_temp &&
            cpu_temperature <= rules[i].max_temp) {
            apply_fan_level(rules[i].fan_level);
            break;
        }
    }
}

static void prompt_restart(void) {
    char choice[8];

    printf(YELLOW "\nSystem restart is required. Restart now? (y/n): " RESET);
    fflush(stdout);

    if (!fgets(choice, sizeof(choice), stdin)) {
        return;
    }

    if (choice[0] == 'y' || choice[0] == 'Y') {
        system("sudo reboot");
    } else {
        printf("Restart skipped.\n");
    }
}

static void install_tpctl(void) {
    install_dependencies();
    configure_thinkpad_acpi();
    create_systemd_service();
    enable_and_start_service();
    create_autostart_entry();
    create_default_config();

    printf(GREEN "\nInstallation is complete.\n" RESET);
    printf(GREEN "Default configuration saved to ~/.tpctlconfig\n" RESET);

    prompt_restart();
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <start|install>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (strcmp(argv[1], "install") == 0) {
        install_tpctl();
    } else if (strcmp(argv[1], "start") == 0) {
        FanRule rules[32];
        int rule_count = load_fan_config(rules, 32);

        if (rule_count <= 0) {
            fprintf(stderr, "Failed to load fan config.\n");
            return EXIT_FAILURE;
        }

        while (1) {
            run_fan_controller(rules, rule_count);
            sleep(5);
        }
    } else {
        fprintf(stderr, "Unknown command: %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
