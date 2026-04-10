/*
 * Intel MacBook Sudden Motion Sensor (SMS) reader
 * Reads accelerometer data via IOKit and outputs x,y,z to stdout
 *
 * Compile: gcc -o sms-reader sms-reader.c -framework IOKit -framework CoreFoundation
 */
#include <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} SMSData;

int main(void) {
    /* Try known SMS service names for different Intel Mac models */
    const char *serviceNames[] = {
        "SMCMotionSensor",
        "IOI2CMotionSensor",
        "IOI2CMaxellSensorDriver",
        NULL
    };

    io_service_t service = 0;
    int serviceIndex = -1;

    for (int i = 0; serviceNames[i] != NULL; i++) {
        service = IOServiceGetMatchingService(
            kIOMainPortDefault,
            IOServiceMatching(serviceNames[i])
        );
        if (service) {
            serviceIndex = i;
            break;
        }
    }

    if (!service) {
        fprintf(stderr, "SMS sensor not found on this Mac\n");
        return 1;
    }

    io_connect_t connect;
    kern_return_t kr = IOServiceOpen(service, mach_task_self(), 0, &connect);
    IOObjectRelease(service);

    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "Failed to open SMS service: %d\n", kr);
        return 1;
    }

    fprintf(stderr, "SMS connected (%s)\n", serviceNames[serviceIndex]);

    /* Kernel method index: 5 for SMCMotionSensor, 21 for others */
    uint32_t methodIndex = (serviceIndex == 0) ? 5 : 21;
    SMSData data;
    size_t outputSize;

    while (1) {
        outputSize = sizeof(SMSData);
        kr = IOConnectCallStructMethod(
            connect, methodIndex, NULL, 0, &data, &outputSize
        );

        if (kr == KERN_SUCCESS) {
            printf("%d,%d,%d\n", data.x, data.y, data.z);
            fflush(stdout);
        }

        usleep(50000); /* 50ms = 20Hz */
    }

    IOServiceClose(connect);
    return 0;
}
