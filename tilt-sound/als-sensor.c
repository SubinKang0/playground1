/*
 * Read MacBook ambient light sensor (CurrentLux) via IOKit
 * Uses lid angle proxy: lux changes as you tilt the MacBook screen
 * Compile: gcc -o als-sensor als-sensor.c -framework IOKit -framework CoreFoundation
 */
#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
    int baseLux = -1;

    fprintf(stderr, "ALS sensor starting...\n");

    while (1) {
        io_service_t service = IOServiceGetMatchingService(
            kIOMainPortDefault,
            IOServiceMatching("AppleSPUVD6286")
        );

        if (!service) {
            fprintf(stderr, "ALS sensor not found\n");
            return 1;
        }

        CFNumberRef luxRef = (CFNumberRef)IORegistryEntryCreateCFProperty(
            service, CFSTR("CurrentLux"), kCFAllocatorDefault, 0
        );

        if (luxRef) {
            int lux = 0;
            CFNumberGetValue(luxRef, kCFNumberIntType, &lux);
            CFRelease(luxRef);

            if (baseLux < 0) {
                baseLux = lux;
                fprintf(stderr, "ALS baseline: %d lux\n", baseLux);
            }

            printf("%d,%d\n", lux, baseLux);
            fflush(stdout);
        }

        IOObjectRelease(service);
        usleep(80000); /* 80ms ~= 12Hz */
    }

    return 0;
}
