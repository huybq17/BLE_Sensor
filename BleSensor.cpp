#include "BleSensor.h"
#include <sdbus-c++/sdbus-c++.h>
#include <iostream>
#include <chrono>
#include <thread>
#include <regex>
#include <cmath>

#define TIMEOUT 60U

BleSensor::BleSensor(const std::string &sensor_name)
    : deviceProxy{nullptr}, deviceName{sensor_name},
      cv{}, mtx{}, connected{false}, tempAttrProxy{nullptr}
{
    const std::string OBJECT_PATH { "/org/bluez/hci0" };

    conn = sdbus::createSystemBusConnection();

    bluezProxy = sdbus::createProxy(*conn,
        sdbus::ServiceName{SERVICE_BLUEZ},
        sdbus::ObjectPath{OBJECT_PATH}
    );

    rootProxy = sdbus::createProxy(*conn, 
        sdbus::ServiceName{SERVICE_BLUEZ},
        sdbus::ObjectPath{"/"}
    );
}

BleSensor::~BleSensor() {
    try {
        if (conn) {
            conn->leaveEventLoop();
        }
    } catch (const std::exception& e) {
        std::cerr << "Error leaving event loop: " << e.what() << std::endl;
    }
    
    if (eventLoopThread.joinable()) {
        eventLoopThread.join();
    }
}

bool BleSensor::getBluetoothStatus()
{
    const std::string METHOD_GET { "Get" };
    sdbus::Variant variant;

    // Invoke a method that gets a property as a variant
    bluezProxy->callMethod(METHOD_GET)
        .onInterface(INTERFACE_PROPERTIES)
        .withArguments(INTERFACE_ADAPTER, PROPERTY_POWERED)
        .storeResultsTo(variant);

    return (bool)variant;
}

void BleSensor::setBluetoothStatus(bool enable)
{
    const std::string METHOD_SET { "Set" };

    // Invoke a method that sets a property as a variant
    bluezProxy->callMethod(METHOD_SET)
        .onInterface(INTERFACE_PROPERTIES)
        .withArguments(INTERFACE_ADAPTER, PROPERTY_POWERED, sdbus::Variant(enable))
        // .dontExpectReply();
        .storeResultsTo();
}

void BleSensor::enableScanning(bool enable)
{
    std::cout << (enable?"Start":"Stop") << " scanning\n";
    bluezProxy->callMethod(enable?METHOD_START_DISCOVERY:METHOD_STOP_DISCOVERY)
        .onInterface(INTERFACE_ADAPTER)
        .dontExpectReply();
}

void BleSensor::subscribeToInterfacesAdded()
{
    const std::string INTERFACE_OBJ_MGR { "org.freedesktop.DBus.ObjectManager" };
    const std::string MEMBER_IFACE_ADDED { "InterfacesAdded" };

    auto interfaceAddedCallback = [this](sdbus::ObjectPath path,
                                     std::map<std::string,
                                     std::map<std::string, sdbus::Variant>> dictionary)
    {
        const std::regex DEVICE_INSTANCE_RE{"^/org/bluez/hci[0-9]/dev((_[0-9A-F]{2}){6})$"};
        const std::regex DEVICE_ATTRS_RE{"^/org/bluez/hci\\d/dev(_[0-9A-F]{2}){6}/service\\d{4}/char\\d{4}"};

        std::smatch match;
        std::cout << "(TID: " << std::this_thread::get_id() << ") ";

        if (!connected) {
            if (std::regex_match(path, match, DEVICE_INSTANCE_RE)) {
                std::cout << "Device iface ";

                if (dictionary["org.bluez.Device1"].count("Name") == 1) {
                    auto name = (std::string)(dictionary["org.bluez.Device1"].at("Name"));
                    std::cout << name << " @ " << path << std::endl;

                    if (name == deviceName) {
                        // TEST
                        // enableScanning(false);
                        std::cout << "Connecting to " << name << std::endl;
                        connectToDevice(path);
                    }
                } else {
                    std::cout << "<NAMELESS> @ " << path << std::endl;
                    // TEST
                    // std::cout << match[1] << std::endl;
                    
                    // if (match[1] == "00_70_07_E6_FF_F2") { //00:70:07:e6:ff:f2
                        // std::cout << "Connecting to " << path << std::endl;
                        // connectToDevice(path);

                        // enableScanning(false);
                    // }
                }
            } else {
                std::cout << "*** UNEXPECTED SIGNAL ***";
            }
        } else {
            if (std::regex_match(path, match, DEVICE_ATTRS_RE))
            {
                std::cout << "Characteristic " << path << std::endl;
                if ((dictionary.count("org.bluez.GattCharacteristic1") == 1) &&
                    (dictionary["org.bluez.GattCharacteristic1"].count("UUID") == 1))
                {
                    auto name = (std::string)(dictionary["org.bluez.GattCharacteristic1"].at("UUID"));
                    if (name == "00002a1c-0000-1000-8000-00805f9b34fb")
                    {
                        tempAttrProxy = sdbus::createProxy(*conn, 
                                        sdbus::ServiceName{SERVICE_BLUEZ},
                                        sdbus::ObjectPath{path}
                                    );
                        std::cout << "<<<FOUND>>> " << path << std::endl;
                    }
                }
            }
            else
            {
                std::cout << "Not a characteristic" << std::endl;
            }
        }
    };

    // Let's subscribe for the interfaces added signals (AddMatch)
    rootProxy->uponSignal(MEMBER_IFACE_ADDED).onInterface(INTERFACE_OBJ_MGR).call(interfaceAddedCallback);

    if (!eventLoopThread.joinable())
    {
        eventLoopThread = std::thread([this]{
            if (conn) conn->enterEventLoop();
        });
    }
}

void BleSensor::connectToDevice(sdbus::ObjectPath path)
{  
    const std::string INTERFACE_DEVICE{"org.bluez.Device1"};
    const std::string METHOD_CONNECT{"Connect"};

    auto connectionCallback = [this](std::optional<sdbus::Error> error)
    {  
        std::cout << "Jump into callback function." << std::endl;
        if (error)
        {
            std::cerr << "Got connection error: "
                    << error->getName() << " with message "
                    << error->getMessage() << std::endl;
            return;
        }
        std::unique_lock<std::mutex> lock(mtx);
        std::cout << "Connected!!!" << std::endl;
        connected = true;
        lock.unlock();
        cv.notify_one();
        std::cout << "Finished connection method call" << std::endl;
    };

    deviceProxy = sdbus::createProxy(*conn, 
        sdbus::ServiceName{SERVICE_BLUEZ},
        sdbus::ObjectPath{path}
    );
    deviceProxy->callMethodAsync(METHOD_CONNECT).onInterface(INTERFACE_DEVICE).uponReplyInvoke(connectionCallback);
    std::cout << "Connection method started" << std::endl;
}

float BleSensor::valueFromIeee11073(std::vector<std::uint8_t> binary)
{
    float value = static_cast<float>(binary[0]) + static_cast<float>(binary[1]) * 256.f + static_cast<float>(binary[2]) * 256.f * 256.f;
    float exponent;
    if (binary[3] > 127)
    {
        exponent = static_cast<float>(binary[3]) - 256.f;
    }
    else
    {
        exponent = static_cast<float>(binary[3]);
    }
    return value * pow(10, exponent);
}

void BleSensor::readTemperature()
{
    std::map<std::string, sdbus::Variant> args{{{"offset", sdbus::Variant{std::uint16_t{0}}}}};
    std::vector<std::uint8_t> result;

    tempAttrProxy->callMethod(METHOD_READ)
        .onInterface(INTERFACE_CHAR)
        .withArguments(args)
        .storeResultsTo(result);

    std::cout << "READ: ";
    for (auto value : result)
    {
        std::cout << +value << " ";
    }
    std::vector number(result.begin() + 1, result.end());
    std::cout << "\nTemp: " << valueFromIeee11073(number);
    std::cout << std::endl;
}

void BleSensor::getValue()
{
    readTemperature();
}

void BleSensor::disconnectFromDevice()
{
    const std::string INTERFACE_DEVICE{"org.bluez.Device1"};
    const std::string METHOD_DISCONNECT{"Disconnect"};

    auto disconnectionCallback = [this](std::optional<sdbus::Error> error)
    {
        if (error)
        {
            std::cerr << "Got disconnection error " << error->getName() << " with message " << error->getMessage() << std::endl;
            return;
        }
        std::unique_lock<std::mutex> lock(mtx);
        std::cout << "Disconnected!!!" << std::endl;
        connected = false;
        deviceProxy = nullptr;
        lock.unlock();
        std::cout << "Finished connection method call" << std::endl;
    };

    {
        deviceProxy->callMethodAsync(METHOD_DISCONNECT).onInterface(INTERFACE_DEVICE).uponReplyInvoke(disconnectionCallback);
        std::cout << "Disconnection method started" << std::endl;
    }
}

void BleSensor::disconnect()
{
    std::cout << "Disconnecting from device" << std::endl;
    disconnectFromDevice();
}

void BleSensor::scanAndConnect()
{
    std::cout << "(TID: " << std::this_thread::get_id() << ") ";
    try
    {
        if (getBluetoothStatus())
        {
            std::cout << "Bluetooth powered ON\n";
        } else
        {
            std::cout << "Powering bluetooth ON\n";
            setBluetoothStatus(true);
        }

        std::unique_lock<std::mutex> lock(mtx);
        subscribeToInterfacesAdded();
        enableScanning(true);
        
        // TEST
        // Wait to be connected to the sensor
        // cv.wait(lock, [this]()
        //         { return connected; });
        if (!cv.wait_for(lock, std::chrono::seconds(TIMEOUT), [this]() { 
            return connected; 
        })) {
            std::cerr << "Connection timeout" << std::endl;
            enableScanning(false);
            throw std::runtime_error("Failed to connect to device within timeout");
        }

        enableScanning(false);

    }
    catch(sdbus::Error& error)
    {
        std::cerr << "ERR: on scanAndConnect(): " << error.getName() << " with message " << error.getMessage() << std::endl;
    }
}
