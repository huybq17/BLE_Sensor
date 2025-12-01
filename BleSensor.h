#ifndef BLE_SENSOR_H
#define BLE_SENSOR_H

#include <sdbus-c++/sdbus-c++.h>
#include <memory>
#include <condition_variable>

class BleSensor
{
private:
    inline static const std::string SERVICE_BLUEZ{"org.bluez"};
    inline static const std::string INTERFACE_ADAPTER{ "org.bluez.Adapter1" };
    inline static const std::string PROPERTY_POWERED{ "Powered" };
    inline static const std::string INTERFACE_PROPERTIES{ "org.freedesktop.DBus.Properties" };

    inline static const std::string METHOD_START_DISCOVERY { "StartDiscovery" };
    inline static const std::string METHOD_STOP_DISCOVERY { "StopDiscovery" };

    inline static const std::string INTERFACE_CHAR{"org.bluez.GattCharacteristic1"};
    inline static const std::string METHOD_READ{"ReadValue"};

    std::unique_ptr<sdbus::IProxy> bluezProxy;
    std::unique_ptr<sdbus::IConnection> conn;

    std::unique_ptr<sdbus::IConnection> rootConn;
    std::unique_ptr<sdbus::IProxy> rootProxy;
    std::thread eventLoopThread;

    const std::string deviceName;
    std::unique_ptr<sdbus::IProxy> deviceProxy;
    std::mutex mtx;
    std::condition_variable cv;
    bool connected;

    std::unique_ptr<sdbus::IProxy> tempAttrProxy;

    void setBluetoothStatus(bool enable);
    bool getBluetoothStatus();
    void enableScanning(bool enable);
    void subscribeToInterfacesAdded();
    void connectToDevice(sdbus::ObjectPath path);
    void readTemperature();
    float valueFromIeee11073(std::vector<std::uint8_t> binary);
    void disconnectFromDevice();
public:
    BleSensor(const std::string &sensor_name);
    ~BleSensor();
    void scanAndConnect();
    void getValue();
    void disconnect();
};

#endif //  BLE_SENSOR_H
