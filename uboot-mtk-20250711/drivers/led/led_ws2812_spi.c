// SPDX-License-Identifier: GPL-2.0+
/* Redmi AX6000 status and network LEDs on the SPI1 MOSI line. */
#include <dm.h>
#include <errno.h>
#include <led.h>
#include <spi.h>
#include <spi-mem.h>

/* One 3-bit symbol per LED bit. 24 zero bytes give 80 us low at 2.4 MHz. */
#define RESET_BYTES 24
#define PIXEL_BYTES 9
#define NUM_PIXELS 2

static int ws2812_set_state(struct udevice *dev, enum led_state_t state)
{
	enum led_state_t *last = dev_get_priv(dev);
	struct spi_slave *slave = dev_get_parent_priv(dev);
	u8 frame[RESET_BYTES * 2 + PIXEL_BYTES * NUM_PIXELS] = { 0 };
	u8 *out = frame + RESET_BYTES;
	struct spi_mem_op op;
	int i, ret;

	if (state == LEDST_TOGGLE)
		state = *last == LEDST_ON ? LEDST_OFF : LEDST_ON;
	if (state != LEDST_OFF && state != LEDST_ON)
		return -ENOSYS;

	/* Each RGB byte is either eight 100 pulses or eight 110 pulses.
	 * Blue is the third byte of each pixel. Update both in one transfer.
	 */
	for (i = 0; i < NUM_PIXELS * 3; i++) {
		bool high = (i % 3 == 2) && state == LEDST_ON;

		*out++ = high ? 0xdb : 0x92;
		*out++ = high ? 0x6d : 0x49;
		*out++ = high ? 0xb6 : 0x24;
	}

	/* The mandatory IPM opcode extends the leading low interval. */
	op = (struct spi_mem_op)SPI_MEM_OP(
		SPI_MEM_OP_CMD(0, 1), SPI_MEM_OP_NO_ADDR, SPI_MEM_OP_NO_DUMMY,
		SPI_MEM_OP_DATA_OUT(sizeof(frame), frame, 1));
	ret = spi_mem_exec_op(slave, &op);
	if (!ret)
		*last = state;
	return ret;
}

static enum led_state_t ws2812_get_state(struct udevice *dev)
{
	return *(enum led_state_t *)dev_get_priv(dev);
}

static int ws2812_led_probe(struct udevice *dev)
{
	struct spi_slave *slave = dev_get_parent_priv(dev);

	if (!slave || !slave->max_hz)
		return -ENODEV;
	if (dev_read_u32_default(dev, "chip-num", 0) != NUM_PIXELS)
		return -EINVAL;
	return 0;
}

static int ws2812_led_remove(struct udevice *dev)
{
	/* An LED failure must never block kernel handoff. */
	ws2812_set_state(dev, LEDST_OFF);
	return 0;
}

static const struct led_ops ws2812_led_ops = {
	.set_state = ws2812_set_state,
	.get_state = ws2812_get_state,
};

static const struct udevice_id ws2812_ids[] = {
	{ .compatible = "xiaomi,HM0807A" },
	{ }
};

U_BOOT_DRIVER(ws2812_spi) = {
	.name = "ws2812_spi",
	.id = UCLASS_LED,
	.of_match = ws2812_ids,
	.ops = &ws2812_led_ops,
	.probe = ws2812_led_probe,
	.remove = ws2812_led_remove,
	.flags = DM_FLAG_OS_PREPARE,
	.priv_auto = sizeof(enum led_state_t),
};
