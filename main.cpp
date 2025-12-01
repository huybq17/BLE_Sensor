#include <iostream>
#include "BleSensor.h"
#include <thread>

int main(int argc, char *argv[])
{
    std::cout << "Noise Collector BLE" << std::endl;
    BleSensor bleSensor{"ESP32-BLE"};
    bleSensor.scanAndConnect();
    std::this_thread::sleep_for(std::chrono::seconds(5));
    bleSensor.getValue();
    std::this_thread::sleep_for(std::chrono::seconds(5));
    bleSensor.disconnect();
}
