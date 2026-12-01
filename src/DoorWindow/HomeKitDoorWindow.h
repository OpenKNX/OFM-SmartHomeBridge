#pragma once

#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelDoorWindow.h"

enum DoorWindowType
{
    Window = 90,
    Door = 91,
    GarageDoor = 92
};

class HomeKitDoorWindow : public DoorWindowBridge
{
private:
    const static uint8_t NoReceivedTargetPosition = 255;

    int device;
    uint8_t receivedTargetPosition = NoReceivedTargetPosition;
    HomeKit::Characteristic::CurrentPosition *currentPosition = nullptr;
    HomeKit::Characteristic::TargetPosition *targetPosition = nullptr;
    HomeKit::Characteristic::PositionState *positionState = nullptr;
    HomeKit::Characteristic::CurrentDoorState *currentDoorState = nullptr;
    HomeKit::Characteristic::TargetDoorState *targetDoorState = nullptr;
    HomeKit::Characteristic::ObstructionDetected *obstructionDetected = nullptr;
    DoorWindowType type;

    class ServiceImplementationDoor : public HomeKit::Service::Door
    {
        HomeKitDoorWindow* parent;
        virtual bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationDoor(HomeKitDoorWindow* parent) : parent(parent)
        {
        }
    };
    class ServiceImplementationWindow : public HomeKit::Service::Window
    {
        HomeKitDoorWindow* parent;
        virtual bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationWindow(HomeKitDoorWindow* parent) : parent(parent)
        {
        }
    };
    class ServiceImplementationGarageDoor : public HomeKit::Service::GarageDoorOpener
    {
        HomeKitDoorWindow* parent;
        virtual bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationGarageDoor(HomeKitDoorWindow* parent) : parent(parent)
        {
        }
    };
protected:
   DoorWindowMoveState receivedMovement = DoorWindowMoveState::DoorWindowMoveStateHold;
 
public:
    HomeKitDoorWindow(int device);
    virtual void setup(uint8_t _channelIndex) override;

    virtual boolean update();
    virtual void setPosition(uint8_t position) override;
    virtual void setMovement(DoorWindowMoveState movement) override;
    virtual void setObstructionDetected(bool obstructionDetected) override;
};

#endif