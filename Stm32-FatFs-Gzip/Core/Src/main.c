/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2022 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "fatfs.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include <stdarg.h> //for va_list var arg functions
#include "../../uzlib/uzlib.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
//define FNAME_ENABLE
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c2;

SPI_HandleTypeDef hspi1;
SPI_HandleTypeDef hspi2;

TSC_HandleTypeDef htsc;

UART_HandleTypeDef huart4;

/* USER CODE BEGIN PV */
FATFS 	FatFs;	    // FATFS handle
FRESULT fres; 		// Common result code
FIL		fil;		// File object structure
UINT 	bw;         // 	Pointer to number of bytes written
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C2_Init(void);
static void MX_SPI2_Init(void);
static void MX_TSC_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART4_UART_Init(void);
/* USER CODE BEGIN PFP */
void printk(const char*, ...);
int write_callback(void *ctx, const unsigned char *buf, int len);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_I2C2_Init();
  MX_SPI2_Init();
  MX_TSC_Init();
  MX_SPI1_Init();
  MX_USART4_UART_Init();
  MX_FATFS_Init();
  /* USER CODE BEGIN 2 */


  // #################################" Compressing text to GZIP (Streaming) "################################# //

#define DICT_SIZE     2048
#define CHUNK_SIZE    256
#define HASH_BITS     9
#define OUTBUF_SIZE   256

  fres = f_mount(&FatFs, "", 1); // 1 -> Mount now

  	  if (fres == FR_OK) {
  		  printk("\n Compressing (Streaming) \n");
  	      printk("\n Mount SDCard \n");

		  const char *source_name 		= "demo.txt";
		  const char *destination_name 	= "demo.gz";

  	      // Open source file
  	      FIL src_fil;
  	      fres = f_open(&src_fil, source_name, FA_READ);
  	      if (fres != FR_OK) {
  	    	printk("\n Error opening source file: %d\n", fres);
  	    	f_mount(NULL, "", 0);
  	    	return -1;
  	      }

  	      // Get source file size for CRC calculation
  	      unsigned long src_len = f_size(&src_fil);

  	      // Allocate buffers
  	      uint8_t *window = malloc(DICT_SIZE + CHUNK_SIZE);
  	      uint8_t *outbuf = malloc(OUTBUF_SIZE);
  	      uzlib_hash_entry_t *hash_table = malloc(sizeof(uzlib_hash_entry_t) * (1 << HASH_BITS));

  	      if (window == NULL || outbuf == NULL || hash_table == NULL) {
  	    	printk("\n Memory allocation error \n");
  	    	if (window) free(window);
  	    	if (outbuf) free(outbuf);
  	    	if (hash_table) free(hash_table);
  	    	f_close(&src_fil);
  	    	f_mount(NULL, "", 0);
  	    	return -1;
  	      }

  	      // Initialize compression structure
  	      struct uzlib_comp comp = {0};
  	      comp.dict_size = DICT_SIZE;
  	      comp.hash_bits = HASH_BITS;
  	      comp.hash_table = hash_table;
  	      memset(comp.hash_table, 0, sizeof(uzlib_hash_entry_t) * (1 << HASH_BITS));
  	      comp.outbuf = outbuf;
  	      comp.outsize = OUTBUF_SIZE;
  	      comp.outlen = 0;

  	      // Open destination file
  	      fres = f_open(&fil, destination_name, FA_WRITE | FA_OPEN_ALWAYS | FA_CREATE_ALWAYS);
  	      if (fres != FR_OK) {
  	    	printk("\n Error opening destination file: %d\n", fres);
  	    	free(window);
  	    	free(outbuf);
  	    	free(hash_table);
  	    	f_close(&src_fil);
  	    	f_mount(NULL, "", 0);
  	    	return -1;
  	      }

  	      // Write GZIP header
  	      uint32_t mtime = 720489600;
  	      f_putc(0x1f, &fil);
  	      f_putc(0x8b, &fil);
  	      f_putc(0x08, &fil);
  	      f_putc(0x00, &fil);
  	      f_write(&fil, &mtime, sizeof(mtime), &bw);
  	      f_putc(0x04, &fil);
  	      f_putc(0x03, &fil);

	      comp.out_cb = write_callback;
	      comp.out_cb_ctx = &fil;

  	      // Start compression
  	      zlib_start_block(&comp);

  	      // Streaming loop
  	      uint8_t *cursor = window;
  	      size_t buf_used = 0;
  	      int error = 0;

  	      while (!error) {
  	    	  UINT br;
  	    	  fres = f_read(&src_fil, window + buf_used, CHUNK_SIZE, &br);

  	    	  if (br == 0) {
  	    		  // EOF - final compression with remaining data
  	    		  size_t remaining = (window + buf_used) - cursor;
  	    		  if (remaining > 0) {
  	    			  uzlib_compress(&comp, cursor, remaining, 1);
  	    		  }
  	    		  break;
  	    	  }

  	    	  buf_used += br;

  	    	  // Compress from cursor to end of valid data
  	    	  size_t src_len = (window + buf_used) - cursor;
  	    	  unsigned consumed = uzlib_compress(&comp, cursor, src_len, 0);

  	    	  // Check for callback error
  	    	  if (comp.out_cb_error) {
  	    		  printk("\n Write error during compression\n");
  	    		  error = 1;
  	    		  break;
  	    	  }

  	    	  // Advance cursor past consumed bytes
  	    	  cursor += consumed;

  	    	  // Calculate unconsumed bytes
  	    	  size_t unconsumed = (window + buf_used) - cursor;

  	    	  // Check if shift needed
  	    	  if ((cursor - window) + CHUNK_SIZE > DICT_SIZE + CHUNK_SIZE) {
  	    		  size_t shift_bytes = cursor - window;
  	    		  uzlib_hash_shift(&comp, shift_bytes, window);
  	    		  memmove(window, cursor, unconsumed);
  	    		  cursor = window;
  	    		  buf_used = unconsumed;
  	    	  }
  	      }

  	      // Finish compression block
  	      zlib_finish_block(&comp);

  	      // Final flush for partial buffer
  	      if (comp.outlen > 0) {
  	    	  if (comp.out_cb(comp.out_cb_ctx, comp.outbuf, comp.outlen) != 0) {
  	    		  printk("\n Error during final flush\n");
  	    		  error = 1;
  	    	  }
  	      }

  	      if (!error) {
	    	  // Calculate and write CRC
	    	  uint32_t crc = ~uzlib_crc32(NULL, 0, ~0);  // Initialize CRC
	    	  f_rewind(&src_fil);
	    	  uint8_t crc_buf[CHUNK_SIZE];
	    	  UINT crc_br;
	    	  while ((f_read(&src_fil, crc_buf, CHUNK_SIZE, &crc_br) == FR_OK) && (crc_br > 0)) {
	    		  crc = ~uzlib_crc32(crc_buf, crc_br, ~crc);
	    	  }

	    	  f_write(&fil, &crc, sizeof(crc), &bw);
	    	  f_write(&fil, &src_len, sizeof(src_len), &bw);

  	    	  unsigned long file_size = f_size(&fil);
	    	  printk("\n Successfully compressed! %s -> %s (%lu bytes)\n", source_name, destination_name, file_size);
	      } else {
  	    	  printk("\n Compression failed\n");
  	      }

  	      // Cleanup
  	      f_close(&fil);
  	      f_close(&src_fil);
  	      free(window);
  	      free(outbuf);
  	      free(hash_table);

  	  }
  	  f_mount(NULL, "", 0);
  	  printk("\n Unmount SDCard \n");

  // #################################" Decompressing GZIP to text "################################# //


  	fres = f_mount(&FatFs, "", 1); // 1 -> Mount now

  		  if (fres == FR_OK)

  		  {

  	  		printk("\n Decompressing \n");
    	    printk("\n Mount SDCard \n");

  			const char 		*compressed_file = "demo.gz";
  			unsigned char 	*dest;
  			unsigned int	len;
  			unsigned int	dlen,outlen;

  			uint8_t res;

  			uzlib_init();

  			fres = f_open(&fil, compressed_file, FA_READ);

  			f_lseek(&fil, f_size(&fil));

  			len = f_tell(&fil);
  			f_rewind(&fil);

  			BYTE *data;
  			data = (BYTE *) malloc(len);

  			memset(data,0,len);

  			fres = f_read(&fil, data, len, &bw);

  			f_close(&fil);

  			if (len < 4) {

  				printk("\n File too small \n");
  				return -1;

  			}

  			dlen =            data[len - 1];
  			dlen = 256*dlen + data[len - 2];
  			dlen = 256*dlen + data[len - 3];
  			dlen = 256*dlen + data[len - 4];

  			outlen = dlen;
  			/* there can be mismatch between length in the trailer and actual
  			data stream; to avoid buffer overruns on overlong streams, reserve
  			one extra byte */

  			dlen++;
  			dest = (unsigned char *)malloc(dlen);

  			if (dest == NULL) {

  				printk("\n Memory allocation error \n");
  				return -1;
  			}

  			struct uzlib_uncomp d;

  			uzlib_uncompress_init(&d, NULL, 0);

  			d.source = data;
  			d.source_limit = data + len - 4;
  			d.source_read_cb = NULL;

#ifdef FNAME_ENABLE

  			char *original_name;

  			res = uzlib_gzip_parse_header_fname(&d,&original_name);

  			if (res != TINF_OK) {

  				printk("\n Error parsing header: %d\n", res);
  				return res;

  			}

  			printk("\n Original file name : %s",original_name);

#else
  			res = uzlib_gzip_parse_header(&d);

  			if (res != TINF_OK) {

  				printf("Error parsing header: %d\n", res);
  				return res;

  			}

#endif
  			d.dest_start = d.dest = dest;


  			while (dlen)

  			{

				unsigned int chunk_len = dlen < 1 ? dlen : 1;
				d.dest_limit = d.dest + chunk_len;
				res = uzlib_uncompress_chksum(&d);
				dlen -= chunk_len;
				if (res != TINF_OK) {
					break;
					}
  			}

  			if (res != TINF_DONE)
  			{
  				printk("\n Error during decompression: %d\n", res);
  				return res;

  			}
  			printk("\n Decompressed %d bytes\n", d.dest - dest);

  			dest[outlen]  = '\0';

  			printk("\n Data : \n %s",dest);

  			free(data);
  			free(dest);

  		  }

	  f_mount(NULL, "", 0);
	  printk("\n Unmount SDCard \n");

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL6;
  RCC_OscInitStruct.PLL.PREDIV = RCC_PREDIV_DIV1;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief I2C2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C2_Init(void)
{

  /* USER CODE BEGIN I2C2_Init 0 */

  /* USER CODE END I2C2_Init 0 */

  /* USER CODE BEGIN I2C2_Init 1 */

  /* USER CODE END I2C2_Init 1 */
  hi2c2.Instance = I2C2;
  hi2c2.Init.Timing = 0x20303E5D;
  hi2c2.Init.OwnAddress1 = 0;
  hi2c2.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c2.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c2.Init.OwnAddress2 = 0;
  hi2c2.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c2.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c2.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c2) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Analogue filter
  */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c2, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Digital filter
  */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c2, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C2_Init 2 */

  /* USER CODE END I2C2_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 7;
  hspi1.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi1.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief SPI2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI2_Init(void)
{

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_4BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_4;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 7;
  hspi2.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi2.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */

}

/**
  * @brief TSC Initialization Function
  * @param None
  * @retval None
  */
static void MX_TSC_Init(void)
{

  /* USER CODE BEGIN TSC_Init 0 */

  /* USER CODE END TSC_Init 0 */

  /* USER CODE BEGIN TSC_Init 1 */

  /* USER CODE END TSC_Init 1 */

  /** Configure the TSC peripheral
  */
  htsc.Instance = TSC;
  htsc.Init.CTPulseHighLength = TSC_CTPH_2CYCLES;
  htsc.Init.CTPulseLowLength = TSC_CTPL_2CYCLES;
  htsc.Init.SpreadSpectrum = DISABLE;
  htsc.Init.SpreadSpectrumDeviation = 1;
  htsc.Init.SpreadSpectrumPrescaler = TSC_SS_PRESC_DIV1;
  htsc.Init.PulseGeneratorPrescaler = TSC_PG_PRESC_DIV4;
  htsc.Init.MaxCountValue = TSC_MCV_8191;
  htsc.Init.IODefaultMode = TSC_IODEF_OUT_PP_LOW;
  htsc.Init.SynchroPinPolarity = TSC_SYNC_POLARITY_FALLING;
  htsc.Init.AcquisitionMode = TSC_ACQ_MODE_NORMAL;
  htsc.Init.MaxCountInterrupt = DISABLE;
  htsc.Init.ChannelIOs = TSC_GROUP1_IO3|TSC_GROUP2_IO3|TSC_GROUP3_IO2;
  htsc.Init.ShieldIOs = 0;
  htsc.Init.SamplingIOs = TSC_GROUP1_IO4|TSC_GROUP2_IO4|TSC_GROUP3_IO3;
  if (HAL_TSC_Init(&htsc) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TSC_Init 2 */

  /* USER CODE END TSC_Init 2 */

}

/**
  * @brief USART4 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART4_UART_Init(void)
{

  /* USER CODE BEGIN USART4_Init 0 */

  /* USER CODE END USART4_Init 0 */

  /* USER CODE BEGIN USART4_Init 1 */

  /* USER CODE END USART4_Init 1 */
  huart4.Instance = USART4;
  huart4.Init.BaudRate = 38400;
  huart4.Init.WordLength = UART_WORDLENGTH_8B;
  huart4.Init.StopBits = UART_STOPBITS_1;
  huart4.Init.Parity = UART_PARITY_NONE;
  huart4.Init.Mode = UART_MODE_TX_RX;
  huart4.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart4.Init.OverSampling = UART_OVERSAMPLING_16;
  huart4.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart4.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart4) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART4_Init 2 */

  /* USER CODE END USART4_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, NCS_MEMS_SPI_Pin|EXT_RESET_Pin|LD3_Pin|LD6_Pin
                          |LD4_Pin|LD5_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(SPI1_CS_GPIO_Port, SPI1_CS_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : NCS_MEMS_SPI_Pin EXT_RESET_Pin LD3_Pin LD6_Pin
                           LD4_Pin LD5_Pin */
  GPIO_InitStruct.Pin = NCS_MEMS_SPI_Pin|EXT_RESET_Pin|LD3_Pin|LD6_Pin
                          |LD4_Pin|LD5_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : MEMS_INT1_Pin MEMS_INT2_Pin */
  GPIO_InitStruct.Pin = MEMS_INT1_Pin|MEMS_INT2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_EVT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_EVT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : SPI1_CS_Pin */
  GPIO_InitStruct.Pin = SPI1_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(SPI1_CS_GPIO_Port, &GPIO_InitStruct);

}

/* USER CODE BEGIN 4 */
void printk(const char *fmt, ...)
{
	static char buffer[256];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buffer, sizeof(buffer), fmt, args);
	va_end(args);

	int len = strlen(buffer);
	HAL_UART_Transmit(&huart4, (uint8_t*) buffer, len, -1);
}

int write_callback(void *ctx, const unsigned char *buf, int len)
{
	if (len == 0) return 0;
	FIL *f = (FIL *)ctx;
	UINT bytes_written;
	FRESULT res = f_write(f, buf, len, &bytes_written);
	if (res != FR_OK || bytes_written != (UINT)len) {
		return -1;
	}
	return 0;
}

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
