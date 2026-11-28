/*
 * Standalone MPU6500 test/monitor tool for the Echo Nano IMU driver.
 *
 * It does not use LVGL, GTK or echodashd. Run it on the board with:
 *   ./imu_test --duration 5
 *   ./imu_test --calibrate gyro --calibrate accel --cal-file ./imu.cal
 *   ./imu_test --raw --duration 10
 */
#define _GNU_SOURCE
#include "echo_imu.h"

#include <errno.h>
#include <getopt.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define RAD_TO_DEG 57.29577951308232

static volatile sig_atomic_t g_stop;

static void on_signal(int signal_number)
{
    (void)signal_number;
    g_stop = 1;
}

static uint64_t monotonic_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void sleep_until_ns(uint64_t deadline)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(deadline / 1000000000ULL);
    ts.tv_nsec = (long)(deadline % 1000000000ULL);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) {
    }
}

static void usage(const char *name)
{
    printf(
        "Usage: %s [options]\n"
        "\n"
        "  -d, --device PATH       I2C device (default %s)\n"
        "  -a, --address ADDR     7-bit address (default 0x%02X)\n"
        "  -r, --rate HZ          sample rate 4..1000 (default 100)\n"
        "      --accel-range G   2, 4, 8 or 16 (default 2)\n"
        "      --gyro-range DPS  250, 500, 1000 or 2000 (default 250)\n"
        "      --dlpf CFG        0..7 (default 3: 41 Hz gyro / 44.8 Hz accel)\n"
        "      --beta VALUE      Madgwick beta (default 0.1)\n"
        "      --axis-map A,B,C  output axes, e.g. z,y,x (default x,y,z)\n"
        "      --axis-sign S,S,S + or - per output axis (default +,+,+)\n"
        "      --int             enable the DATA_READY interrupt pin\n"
        "      --cal-file PATH   calibration file (default %s)\n"
        "      --calibrate WHAT  gyro, accel, six, all; may be repeated\n"
        "      --duration SEC    stop after SEC seconds (0 = until Ctrl-C)\n"
        "      --reinit N        after streaming, run N deinit/init cycles\n"
        "  -n, --samples N       stop after N read attempts\n"
        "      --raw             also print raw register values\n"
        "  -h, --help            show this help\n"
        "\n"
        "Six-position calibration is interactive: it prompts for each face.\n"
        "Yaw is gyro-integrated and drifts; the MPU6500 has no magnetometer.\n",
        name, ECHO_IMU_DEFAULT_I2C_DEVICE, ECHO_IMU_DEFAULT_ADDRESS,
        ECHO_IMU_DEFAULT_CAL_PATH);
}

static int parse_u32(const char *text, uint32_t *out)
{
    char *end = NULL;
    errno = 0;
    unsigned long value = strtoul(text, &end, 0);
    if (!text[0] || *end != '\0' || errno == ERANGE || value > UINT32_MAX)
        return -1;
    *out = (uint32_t)value;
    return 0;
}

static int parse_u64(const char *text, uint64_t *out)
{
    char *end = NULL;
    if (!text[0] || text[0] == '-')
        return -1;
    errno = 0;
    unsigned long long value = strtoull(text, &end, 0);
    if (*end != '\0' || errno == ERANGE)
        return -1;
    *out = (uint64_t)value;
    return 0;
}

static int parse_double(const char *text, double *out)
{
    char *end = NULL;
    errno = 0;
    double value = strtod(text, &end);
    if (!text[0] || *end != '\0' || errno == ERANGE || !isfinite(value))
        return -1;
    *out = value;
    return 0;
}

static int parse_axis_map(const char *text, int8_t map[3])
{
    char a, b, c;
    if (sscanf(text, "%c,%c,%c", &a, &b, &c) != 3)
        return -1;
    char axes[3] = { a, b, c };
    for (int i = 0; i < 3; i++) {
        switch (axes[i]) {
        case 'x': case 'X': map[i] = 0; break;
        case 'y': case 'Y': map[i] = 1; break;
        case 'z': case 'Z': map[i] = 2; break;
        default: return -1;
        }
    }
    return 0;
}

static int parse_axis_sign(const char *text, int8_t sign[3])
{
    char a, b, c;
    if (sscanf(text, "%c,%c,%c", &a, &b, &c) != 3)
        return -1;
    char signs[3] = { a, b, c };
    for (int i = 0; i < 3; i++) {
        if (signs[i] == '+') sign[i] = 1;
        else if (signs[i] == '-') sign[i] = -1;
        else return -1;
    }
    return 0;
}

static int parse_calibration(const char *text, unsigned *flags)
{
    char *copy = strdup(text);
    if (!copy)
        return -1;
    int ok = 0;
    for (char *token = strtok(copy, ","); token; token = strtok(NULL, ",")) {
        while (*token == ' ' || *token == '\t')
            token++;
        if (strcmp(token, "gyro") == 0)
            *flags |= ECHO_IMU_CAL_GYRO;
        else if (strcmp(token, "accel") == 0)
            *flags |= ECHO_IMU_CAL_ACCEL;
        else if (strcmp(token, "six") == 0)
            *flags |= ECHO_IMU_CAL_ACCEL_SIX | ECHO_IMU_CAL_ACCEL;
        else if (strcmp(token, "all") == 0)
            *flags |= ECHO_IMU_CAL_ALL;
        else
            ok = -1;
    }
    free(copy);
    return ok;
}

static int progress_cb(const char *message, void *user)
{
    (void)user;
    printf("[cal] %s\n", message);
    fflush(stdout);
    if (strstr(message, "press Enter")) {
        if (!isatty(STDIN_FILENO)) {
            fprintf(stderr, "[cal] interactive stdin is required for "
                            "six-position calibration\n");
            return 1;
        }
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
        if (ch == EOF)
            return 1;
    }
    return 0;
}

static const char *yes_no(int value)
{
    return value ? "yes" : "no";
}

static void print_calibration(const EchoImuCalibration *cal)
{
    printf("calibration:\n");
    printf("  gyro:  valid=%s samples=%u bias=(%.6f %.6f %.6f) rad/s "
           "(%.3f %.3f %.3f deg/s)\n",
           yes_no(cal->gyro_valid), cal->gyro_samples,
           cal->gyro_bias_rps[0], cal->gyro_bias_rps[1],
           cal->gyro_bias_rps[2],
           cal->gyro_bias_rps[0] * RAD_TO_DEG,
           cal->gyro_bias_rps[1] * RAD_TO_DEG,
           cal->gyro_bias_rps[2] * RAD_TO_DEG);
    printf("  accel: valid=%s six_position=%s samples=%u "
           "bias=(%.4f %.4f %.4f) m/s2 scale=(%.6f %.6f %.6f) "
           "g_ref=%.4f m/s2\n",
           yes_no(cal->accel_valid), yes_no(cal->accel_six_position),
           cal->accel_samples,
           cal->accel_bias_mps2[0], cal->accel_bias_mps2[1],
           cal->accel_bias_mps2[2],
           cal->accel_scale[0], cal->accel_scale[1], cal->accel_scale[2],
           cal->gravity_reference_mps2);
}

static void print_status(const EchoImuStatus *status)
{
    printf("status: state=%s who_am_i=0x%02X rate=%u Hz "
           "accel=+/-%d g gyro=+/-%d dps dlpf=%u\n",
           echo_imu_state_name(status->state), status->who_am_i,
           status->sample_rate_hz, (int)status->accel_range,
           (int)status->gyro_range, (unsigned)status->dlpf);
    printf("        reads_ok=%llu reads_failed=%llu consecutive=%u "
           "dropped=%llu pose_valid=%s\n",
           (unsigned long long)status->reads_ok,
           (unsigned long long)status->reads_failed,
           status->consecutive_failures,
           (unsigned long long)status->dropped_samples,
           yes_no(status->pose_valid));
    if (status->last_errno)
        printf("        last_errno=%d (%s): %s\n", status->last_errno,
               strerror(status->last_errno), status->last_error);
    print_calibration(&status->calibration);
}

static void print_sample(const EchoImuSample *sample, double elapsed_s,
                         int print_raw)
{
    double roll = sample->pose.roll_rad * RAD_TO_DEG;
    double pitch = sample->pose.pitch_rad * RAD_TO_DEG;
    double yaw = sample->pose.yaw_rad * RAD_TO_DEG;
    const double *q = sample->pose.quaternion;
    double qn = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    printf("t=%7.3f a=(%7.3f %7.3f %7.3f) g=(%7.3f %7.3f %7.3f) "
           "T=%6.2fC rpy=(%7.2f %7.2f %7.2f)deg "
           "q=(% .4f % .4f % .4f % .4f |q|=%.6f) sample=%s pose=%s",
           elapsed_s,
           sample->accel_mps2[0], sample->accel_mps2[1],
           sample->accel_mps2[2],
           sample->gyro_rps[0], sample->gyro_rps[1], sample->gyro_rps[2],
           sample->temperature_c, roll, pitch, yaw,
           q[0], q[1], q[2], q[3], qn,
           yes_no(sample->valid), yes_no(sample->pose.valid));
    if (print_raw) {
        printf(" raw_a=(%d %d %d) raw_g=(%d %d %d) raw_t=%d",
               sample->raw.accel[0], sample->raw.accel[1],
               sample->raw.accel[2], sample->raw.gyro[0],
               sample->raw.gyro[1], sample->raw.gyro[2],
               sample->raw.temperature);
    }
    putchar('\n');
}

int main(int argc, char **argv)
{
    EchoImuConfig config;
    if (echo_imu_default_config(&config) < 0) {
        fprintf(stderr, "default config failed: %s\n", strerror(errno));
        return 1;
    }
    config.calibration_path = NULL; /* loaded explicitly below */

    const char *cal_path = ECHO_IMU_DEFAULT_CAL_PATH;
    unsigned cal_flags = 0;
    unsigned duration_s = 0;
    uint64_t max_samples = 0;
    unsigned reinit_cycles = 0;
    int print_raw = 0;
    int axis_map_given = 0;
    int axis_sign_given = 0;

    static const struct option long_options[] = {
        { "device", required_argument, NULL, 'd' },
        { "address", required_argument, NULL, 'a' },
        { "rate", required_argument, NULL, 'r' },
        { "accel-range", required_argument, NULL, 1000 },
        { "gyro-range", required_argument, NULL, 1001 },
        { "dlpf", required_argument, NULL, 1002 },
        { "beta", required_argument, NULL, 1003 },
        { "axis-map", required_argument, NULL, 1004 },
        { "axis-sign", required_argument, NULL, 1005 },
        { "int", no_argument, NULL, 1006 },
        { "cal-file", required_argument, NULL, 1007 },
        { "calibrate", required_argument, NULL, 1008 },
        { "duration", required_argument, NULL, 1009 },
        { "samples", required_argument, NULL, 'n' },
        { "raw", no_argument, NULL, 1010 },
        { "reinit", required_argument, NULL, 1011 },
        { "help", no_argument, NULL, 'h' },
        { NULL, 0, NULL, 0 }
    };

    int option;
    while ((option = getopt_long(argc, argv, "d:a:r:n:h", long_options,
                                 NULL)) != -1) {
        switch (option) {
        case 'd':
            config.i2c_device = optarg;
            break;
        case 'a': {
            uint32_t address;
            if (parse_u32(optarg, &address) < 0 || address > 0x7f) {
                fprintf(stderr, "invalid address: %s\n", optarg);
                return 2;
            }
            config.address = (uint8_t)address;
            break;
        }
        case 'r': {
            uint32_t rate;
            if (parse_u32(optarg, &rate) < 0 || rate < 4 || rate > 1000) {
                fprintf(stderr, "invalid rate: %s (expected 4..1000)\n",
                        optarg);
                return 2;
            }
            config.sample_rate_hz = (uint16_t)rate;
            break;
        }
        case 'n':
            if (parse_u64(optarg, &max_samples) < 0) {
                fprintf(stderr, "invalid sample count: %s\n", optarg);
                return 2;
            }
            break;
        case 'h':
            usage(argv[0]);
            return 0;
        case 1000: {
            uint32_t range;
            if (parse_u32(optarg, &range) < 0 ||
                (range != 2 && range != 4 && range != 8 && range != 16)) {
                fprintf(stderr, "invalid accel range: %s\n", optarg);
                return 2;
            }
            config.accel_range = (EchoImuAccelRange)range;
            break;
        }
        case 1001: {
            uint32_t range;
            if (parse_u32(optarg, &range) < 0 ||
                (range != 250 && range != 500 && range != 1000 &&
                 range != 2000)) {
                fprintf(stderr, "invalid gyro range: %s\n", optarg);
                return 2;
            }
            config.gyro_range = (EchoImuGyroRange)range;
            break;
        }
        case 1002: {
            uint32_t dlpf;
            if (parse_u32(optarg, &dlpf) < 0 || dlpf > 7) {
                fprintf(stderr, "invalid DLPF config: %s\n", optarg);
                return 2;
            }
            config.dlpf = (EchoImuDlpf)dlpf;
            break;
        }
        case 1003:
            if (parse_double(optarg, &config.madgwick_beta) < 0 ||
                config.madgwick_beta < 0.0) {
                fprintf(stderr, "invalid beta: %s\n", optarg);
                return 2;
            }
            break;
        case 1004:
            if (parse_axis_map(optarg, config.axis_map) < 0) {
                fprintf(stderr, "invalid axis map: %s (use x,y,z order)\n",
                        optarg);
                return 2;
            }
            axis_map_given = 1;
            break;
        case 1005:
            if (parse_axis_sign(optarg, config.axis_sign) < 0) {
                fprintf(stderr, "invalid axis sign: %s (use +,+,+)\n",
                        optarg);
                return 2;
            }
            axis_sign_given = 1;
            break;
        case 1006:
            config.enable_data_ready_int = 1;
            break;
        case 1007:
            cal_path = optarg;
            break;
        case 1008:
            if (parse_calibration(optarg, &cal_flags) < 0) {
                fprintf(stderr, "invalid calibration selection: %s\n",
                        optarg);
                return 2;
            }
            break;
        case 1009: {
            uint32_t seconds;
            if (parse_u32(optarg, &seconds) < 0) {
                fprintf(stderr, "invalid duration: %s\n", optarg);
                return 2;
            }
            duration_s = seconds;
            break;
        }
        case 1010:
            print_raw = 1;
            break;
        case 1011: {
            uint32_t cycles;
            if (parse_u32(optarg, &cycles) < 0 || cycles > 100) {
                fprintf(stderr, "invalid reinit count: %s\n", optarg);
                return 2;
            }
            reinit_cycles = cycles;
            break;
        }
        default:
            usage(argv[0]);
            return 2;
        }
    }

    if (axis_map_given != axis_sign_given) {
        fprintf(stderr, "--axis-map and --axis-sign must be used together\n");
        return 2;
    }
    if (optind != argc) {
        fprintf(stderr, "unexpected argument: %s\n", argv[optind]);
        return 2;
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    EchoImu imu;
    if (echo_imu_init(&imu, &config) < 0) {
        fprintf(stderr, "IMU init failed: %s\n", echo_imu_last_error(&imu));
        return 1;
    }

    printf("MPU6500: WHO_AM_I=0x%02X at %s address 0x%02X\n",
           imu.who_am_i, imu.config.i2c_device, imu.config.address);
    printf("config: rate=%u Hz accel=+/-%d g gyro=+/-%d dps dlpf=%u "
           "beta=%.3f axis_map=(%d,%d,%d) axis_sign=(%+d,%+d,%+d)\n",
           imu.config.sample_rate_hz, (int)imu.config.accel_range,
           (int)imu.config.gyro_range, (unsigned)imu.config.dlpf,
           imu.config.madgwick_beta, imu.config.axis_map[0],
           imu.config.axis_map[1], imu.config.axis_map[2],
           imu.config.axis_sign[0], imu.config.axis_sign[1],
           imu.config.axis_sign[2]);

    int cal_loaded = 0;
    if (access(cal_path, R_OK) == 0) {
        if (echo_imu_load_calibration(&imu, cal_path) < 0) {
            fprintf(stderr, "calibration load warning: %s\n",
                    echo_imu_last_error(&imu));
        } else {
            printf("calibration loaded from %s\n", cal_path);
            cal_loaded = 1;
        }
    } else if (errno != ENOENT) {
        fprintf(stderr, "calibration file %s is not readable: %s\n", cal_path,
                strerror(errno));
    } else {
        printf("no calibration file at %s; using raw values\n", cal_path);
    }

    if (cal_flags) {
        if (echo_imu_calibrate(&imu, cal_flags, 0, progress_cb, NULL) < 0) {
            fprintf(stderr, "calibration failed: %s\n",
                    echo_imu_last_error(&imu));
            echo_imu_deinit(&imu);
            return 2;
        }
        if (echo_imu_save_calibration(&imu, cal_path) < 0) {
            fprintf(stderr, "calibration save to %s failed: %s\n", cal_path,
                    strerror(errno));
            echo_imu_deinit(&imu);
            return 1;
        }
        printf("calibration saved to %s\n", cal_path);
    }

    EchoImuStatus status;
    if (echo_imu_get_status(&imu, &status) < 0) {
        fprintf(stderr, "status failed: %s\n", strerror(errno));
        echo_imu_deinit(&imu);
        return 1;
    }
    print_status(&status);

    if (cal_flags && duration_s == 0 && max_samples == 0 &&
        reinit_cycles == 0) {
        echo_imu_deinit(&imu);
        return 0;
    }

    unsigned rate = imu.config.sample_rate_hz ? imu.config.sample_rate_hz : 100;
    uint64_t period = 1000000000ULL / rate;
    uint64_t print_every = rate / 5;
    if (print_every == 0)
        print_every = 1;
    uint64_t start = monotonic_ns();
    uint64_t next = start;
    uint64_t attempts = 0;
    uint64_t samples_ok = 0;
    uint64_t read_errors = 0;

    printf("streaming (Ctrl-C to stop)...\n");
    while (!g_stop) {
        uint64_t now = monotonic_ns();
        if (duration_s && now - start >= (uint64_t)duration_s * 1000000000ULL)
            break;
        if (max_samples && attempts >= max_samples)
            break;
        attempts++;

        EchoImuSample sample;
        if (echo_imu_read(&imu, &sample) < 0) {
            read_errors++;
            fprintf(stderr, "read error: %s\n", echo_imu_last_error(&imu));
        } else {
            samples_ok++;
            if (samples_ok == 1 || samples_ok % print_every == 0)
                print_sample(&sample, (double)(sample.raw.timestamp_ns -
                                               start) / 1e9,
                             print_raw);
        }

        now = monotonic_ns();
        next += period;
        if (next <= now)
            next = now + period;
        if (!g_stop)
            sleep_until_ns(next);
    }

    if (echo_imu_get_status(&imu, &status) == 0)
        print_status(&status);
    printf("summary: attempts=%llu samples_ok=%llu read_errors=%llu "
           "dropped=%llu\n",
           (unsigned long long)attempts,
           (unsigned long long)samples_ok,
           (unsigned long long)read_errors,
           (unsigned long long)status.dropped_samples);
    printf("note: roll/pitch are gravity-aided; yaw is gyro-integrated and "
           "drifts because there is no magnetometer.\n");

    int reinit_failed = 0;
    for (unsigned cycle = 1; cycle <= reinit_cycles; cycle++) {
        echo_imu_deinit(&imu);
        if (echo_imu_init(&imu, &config) < 0) {
            fprintf(stderr, "reinit %u: init failed: %s\n", cycle,
                    echo_imu_last_error(&imu));
            reinit_failed = 1;
            break;
        }
        if (cal_loaded && echo_imu_load_calibration(&imu, cal_path) < 0) {
            fprintf(stderr, "reinit %u: calibration reload failed: %s\n",
                    cycle, echo_imu_last_error(&imu));
            reinit_failed = 1;
            break;
        }
        uint64_t ok = 0;
        for (int i = 0; i < 5 && !g_stop; i++) {
            EchoImuSample sample;
            if (echo_imu_read(&imu, &sample) < 0)
                break;
            ok++;
        }
        printf("reinit %u: who_am_i=0x%02X samples=%llu\n", cycle,
               imu.who_am_i, (unsigned long long)ok);
        if (ok != 5) {
            reinit_failed = 1;
            break;
        }
    }

    echo_imu_deinit(&imu);
    return ((samples_ok > 0 || attempts == 0) && !reinit_failed) ? 0 : 1;
}
