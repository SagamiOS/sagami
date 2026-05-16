#include "sagami/kernel/Pic.hpp"

#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {

namespace {

constexpr uint16_t kPic1Command = 0x20;
constexpr uint16_t kPic1Data = 0x21;
constexpr uint16_t kPic2Command = 0xA0;
constexpr uint16_t kPic2Data = 0xA1;

}

void remapPic() {
    const uint8_t mask1 = in8(kPic1Data);
    const uint8_t mask2 = in8(kPic2Data);

    out8(kPic1Command, 0x11);
    ioWait();
    out8(kPic2Command, 0x11);
    ioWait();
    out8(kPic1Data, 0x20);
    ioWait();
    out8(kPic2Data, 0x28);
    ioWait();
    out8(kPic1Data, 0x04);
    ioWait();
    out8(kPic2Data, 0x02);
    ioWait();
    out8(kPic1Data, 0x01);
    ioWait();
    out8(kPic2Data, 0x01);
    ioWait();

    out8(kPic1Data, mask1);
    out8(kPic2Data, mask2);
}

void setIrqMask(uint8_t irq, bool masked) {
    const uint16_t port = irq < 8 ? kPic1Data : kPic2Data;
    const uint8_t bit = static_cast<uint8_t>(1 << (irq % 8));
    uint8_t mask = in8(port);
    if (masked) {
        mask |= bit;
    } else {
        mask &= static_cast<uint8_t>(~bit);
    }
    out8(port, mask);
}

} // namespace sagami::kernel
