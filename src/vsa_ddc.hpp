// Цифровой канал монитора 3dfx. Отвечает на чтение EDID по I²C адресу 0x50
// и удерживает SDA только при передаче нуля или подтверждении приёма.
#pragma once
#include <cstdint>
class VsaDdc {
public:
    /// Обновляет уровни линий, выставленные драйвером через vidSerialParallelPort.
    void drive(bool scl,bool sda);
    /// Фактический уровень разомкнутой линии данных с учётом передатчика монитора.
    bool data() const {return hostData_ && !pullLow_;}
private:
    enum class Phase { idle,address,index,ack,send,receiveAck,ignore };
    Phase phase_{Phase::idle},afterAck_{Phase::idle};
    bool clock_{true},hostData_{true},pullLow_{},ackClock_{};
    uint8_t bits_{},shift_{},index_{};
    void sendBit();
};
