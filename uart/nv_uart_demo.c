// SPDX-License-Identifier: GPL-2.0
/*
 * Example: loopback UART using nv_uart framework
 *
 * Creates /dev/ttyNV0 — bytes written are echoed back to the reader.
 *
 * Load:   sudo insmod build/ko/nv_uart_core.ko && sudo insmod build/ko/nv_uart_demo.ko
 * Test:   build/bin/nv_test_uart
 * Unload: sudo rmmod nv_uart_demo
 */

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/serial_core.h>
#include <linux/tty_flip.h>

#include "nv_uart.h"

#define DRV_NAME	"nv_uart_demo"
#define TTY_NAME	"ttyNV"
#define NV_UART_PORTS	1

static struct nv_uart_driver demo_uart_drv;
static struct nv_uart_port demo_port;

static void demo_start_tx(struct nv_uart_port *np)
{
	struct uart_port *uport = &np->port;
	unsigned char ch;

	lockdep_assert_held(&uport->lock);
	if (!uport->state || !np->active || np->removing)
		return;

	/* serial_core handles x_char, flow control, TX accounting and wakeup. */
	uart_port_tx(uport, ch, true,
		     nv_uart_push_rx_locked(np, &ch, 1));
}

static const struct nv_uart_port_ops demo_port_ops = {
	.start_tx	= demo_start_tx,
};

static int __init demo_init(void)
{
	int ret;

	demo_uart_drv.name = DRV_NAME;
	demo_uart_drv.owner = THIS_MODULE;
	demo_uart_drv.dev_name = TTY_NAME;
	demo_uart_drv.nr_ports = NV_UART_PORTS;

	ret = nv_uart_driver_register(&demo_uart_drv);
	if (ret)
		return ret;

	demo_port.parent = root_device_register(DRV_NAME);
	if (IS_ERR(demo_port.parent)) {
		nv_uart_driver_unregister(&demo_uart_drv);
		return PTR_ERR(demo_port.parent);
	}
	demo_port.type = PORT_16550A; /* virtual FIFO UART */
	demo_port.ops = &demo_port_ops;
	demo_port.uartclk = 1843200;
	demo_port.fifosize = 32;

	ret = nv_uart_port_add(&demo_uart_drv, &demo_port, 0);
	if (ret) {
		root_device_unregister(demo_port.parent);
		nv_uart_driver_unregister(&demo_uart_drv);
		return ret;
	}

	pr_info("nv_uart_demo: /dev/%s0 loopback ready\n", TTY_NAME);
	return 0;
}

static void __exit demo_exit(void)
{
	nv_uart_port_remove(&demo_uart_drv, &demo_port);
	root_device_unregister(demo_port.parent);
	nv_uart_driver_unregister(&demo_uart_drv);
}

module_init(demo_init);
module_exit(demo_exit);

MODULE_AUTHOR("LinuxDriverFramework");
MODULE_DESCRIPTION("UART demo driver (ttyNV loopback)");
MODULE_LICENSE("GPL");
