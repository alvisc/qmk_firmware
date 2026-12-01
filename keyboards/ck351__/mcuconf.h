/*
  ChibiOS - Copyright (C) 2020 Alex Lewontin

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.
*/

#ifndef _MCUCONF_H_
#define _MCUCONF_H_

/*
 * Board setting
 * The following settings override the default settings present in
 * the various device driver implementation headers.
 * Note that the settings for each driver only have effect if the whole
 * driver is enabled in halconf.h.
 *
 * IRQ priorities:
 * 3...0       Lowest...Highest.
 *
 * DMA priorities:
 * 5...0        Lowest...Highest.
 */

/*
 * HAL driver system settings.
 */
#define NUC121_HSE_ENABLED FALSE
#define NUC121_HSI_ENABLED TRUE
#define NUC121_PLL_ENABLED FALSE
#define NUC121_USB_USE_USB0 TRUE
#define NUC121_USB_USE_USB1 TRUE
#define NUC121_USB_KEEP_PHY_ON_SUSPEND

#define HAL_USE_GPT TRUE
#define NUC121_GPT_USE_TIMER3 TRUE
#define NUC121_GPT_TIMER3_IRQ_PRIORITY  3

#define NUC121_SERIAL_USE_UART0 TRUE
#define NUC121_SERIAL_CLKSRC NUC121_SERIAL_CLKSRC_HSI

#undef HAL_USE_I2C
#define HAL_USE_I2C FALSE

#define NUC121_MCUCONF

#endif /* _MCUCONF_H_ */
