/*
 * Read MacBook accelerometer/motion data via SMC keys
 * Compile: gcc -o smc-sensor smc-sensor.c -framework IOKit -framework CoreFoundation
 */
#include <IOKit/IOKitLib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define KERNEL_INDEX_SMC 2

typedef struct {
    char major;
    char minor;
    char build;
    char reserved;
    unsigned short release;
} SMCKeyInfoVers;

typedef struct {
    unsigned int dataSize;
    unsigned int dataType;
    char dataAttributes;
} SMCKeyInfoData;

typedef struct {
    unsigned int key;
    SMCKeyInfoVers vers;
    SMCKeyInfoData keyInfo;
    char result;
    char status;
    char data8;
    unsigned int data32;
    unsigned char bytes[32];
} SMCParamStruct;

static io_connect_t conn;

unsigned int to_uint32(const char *s) {
    return ((unsigned int)s[0] << 24) | ((unsigned int)s[1] << 16) |
           ((unsigned int)s[2] << 8)  | (unsigned int)s[3];
}

kern_return_t smc_call(int index, SMCParamStruct *in, SMCParamStruct *out) {
    size_t inSize = sizeof(SMCParamStruct);
    size_t outSize = sizeof(SMCParamStruct);
    return IOConnectCallStructMethod(conn, index, in, inSize, out, &outSize);
}

kern_return_t smc_read_key(const char *key, unsigned char *buf, unsigned int *size) {
    SMCParamStruct in = {0}, out = {0};

    /* Get key info */
    in.data8 = 9; /* kSMCGetKeyInfo */
    in.key = to_uint32(key);
    if (smc_call(KERNEL_INDEX_SMC, &in, &out) != KERN_SUCCESS) return -1;

    /* Read key */
    memset(&in, 0, sizeof(in));
    in.data8 = 5; /* kSMCReadKey */
    in.key = to_uint32(key);
    in.keyInfo.dataSize = out.keyInfo.dataSize;
    if (smc_call(KERNEL_INDEX_SMC, &in, &out) != KERN_SUCCESS) return -1;

    *size = out.keyInfo.dataSize;
    memcpy(buf, out.bytes, *size);
    return KERN_SUCCESS;
}

int main(void) {
    io_service_t svc = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("AppleSMC"));
    if (!svc) {
        fprintf(stderr, "AppleSMC not found\n");
        return 1;
    }

    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 0, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "Cannot open SMC: %d\n", kr);
        return 1;
    }

    /* Try known accelerometer SMC keys */
    const char *keys_to_try[] = {
        "MO_X", "MO_Y", "MO_Z",   /* Motion X/Y/Z */
        "MOCN",                      /* Motion sensor count */
        "MOTP",                      /* Motion sensor type */
        "ALV0", "ALV1",              /* Ambient light sensor (fallback) */
        NULL
    };

    unsigned char buf[32];
    unsigned int size;
    int found_motion = 0;

    fprintf(stderr, "Probing SMC keys:\n");
    for (int i = 0; keys_to_try[i]; i++) {
        size = 0;
        kr = smc_read_key(keys_to_try[i], buf, &size);
        if (kr == KERN_SUCCESS && size > 0) {
            fprintf(stderr, "  %s: size=%u, data=", keys_to_try[i], size);
            for (unsigned int j = 0; j < size && j < 8; j++)
                fprintf(stderr, "%02x ", buf[j]);
            fprintf(stderr, "\n");
            if (keys_to_try[i][0] == 'M' && keys_to_try[i][1] == 'O')
                found_motion = 1;
        } else {
            fprintf(stderr, "  %s: not available\n", keys_to_try[i]);
        }
    }

    if (found_motion) {
        fprintf(stderr, "Motion sensor found! Streaming...\n");
        while (1) {
            unsigned char xb[32], yb[32], zb[32];
            unsigned int xs, ys, zs;
            smc_read_key("MO_X", xb, &xs);
            smc_read_key("MO_Y", yb, &ys);
            smc_read_key("MO_Z", zb, &zs);

            int16_t x = (xb[0] << 8) | xb[1];
            int16_t y = (yb[0] << 8) | yb[1];
            int16_t z = (zb[0] << 8) | zb[1];
            printf("%d,%d,%d\n", x, y, z);
            fflush(stdout);
            usleep(50000);
        }
    } else {
        /* Fall back to ambient light sensor as indirect angle proxy */
        fprintf(stderr, "No motion keys. Trying ambient light sensor as angle proxy...\n");
        while (1) {
            unsigned char ab[32];
            unsigned int as;
            if (smc_read_key("ALV0", ab, &as) == KERN_SUCCESS && as >= 2) {
                /* ALV0 typically: [valid, level_hi, level_lo, ...] */
                int16_t lux = (ab[0] << 8) | ab[1];
                printf("0,%d,0\n", lux);
                fflush(stdout);
            }
            usleep(100000);
        }
    }

    IOServiceClose(conn);
    return 0;
}
