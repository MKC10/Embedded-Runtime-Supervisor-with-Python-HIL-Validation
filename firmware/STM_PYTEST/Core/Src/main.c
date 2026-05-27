/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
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
#include <string.h>
#include <stdio.h>

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* USER CODE BEGIN 0 */

typedef enum
{
    STATE_INIT = 0,
    STATE_NORMAL,
    STATE_FAULT_LOCKOUT,
    STATE_RECOVERY
} SystemState;

typedef enum
{
    FAULT_NONE = 0,
    FAULT_SENSOR_TIMEOUT,
    FAULT_COMM_TIMEOUT,
    FAULT_DEADLINE_MISS,
    FAULT_INVALID_COMMAND
} FaultType;

/* System state */
SystemState current_state = STATE_INIT;
FaultType current_fault = FAULT_NONE;
FaultType last_fault = FAULT_NONE;

/* Runtime task counters */
uint32_t control_counter = 0;
uint32_t sensor_counter = 0;
uint32_t comm_counter = 0;

/* Task enable flags */
uint8_t sensor_task_enabled = 1;
uint8_t comm_task_enabled = 1;

/* Runtime timing */
uint32_t last_control_tick = 0;
uint32_t last_sensor_tick = 0;
uint32_t last_comm_tick = 0;

uint32_t last_sensor_update_tick = 0;
uint32_t last_comm_update_tick = 0;

/* Fault logging */
uint32_t fault_count = 0;

/* Simulated actuator/PWM output */
uint8_t pwm_duty = 0;

/* Runtime task periods */
#define CONTROL_PERIOD_MS       100U
#define SENSOR_PERIOD_MS        500U
#define COMM_PERIOD_MS          1000U

/* Supervisor timeout limits */
#define SENSOR_TIMEOUT_MS       2000U
#define COMM_TIMEOUT_MS         3000U


void uart_print(const char *msg)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)msg, strlen(msg), HAL_MAX_DELAY);
}


const char* state_to_string(SystemState state)
{
    switch (state)
    {
        case STATE_INIT: return "INIT";
        case STATE_NORMAL: return "NORMAL";
        case STATE_FAULT_LOCKOUT: return "FAULT_LOCKOUT";
        case STATE_RECOVERY: return "RECOVERY";
        default: return "UNKNOWN";
    }
}


const char* fault_to_string(FaultType fault)
{
    switch (fault)
    {
        case FAULT_NONE: return "NONE";
        case FAULT_SENSOR_TIMEOUT: return "SENSOR_TIMEOUT";
        case FAULT_COMM_TIMEOUT: return "COMM_TIMEOUT";
        case FAULT_DEADLINE_MISS: return "DEADLINE_MISS";
        case FAULT_INVALID_COMMAND: return "INVALID_COMMAND";
        default: return "UNKNOWN";
    }
}


void set_pwm_output(uint8_t duty)
{
    if (duty > 100)
    {
        duty = 100;
    }

    if (current_state == STATE_FAULT_LOCKOUT)
    {
        pwm_duty = 0;
    }
    else
    {
        pwm_duty = duty;
    }
}


void enter_fault(FaultType fault)
{
    current_fault = fault;
    last_fault = fault;
    current_state = STATE_FAULT_LOCKOUT;
    fault_count++;

    /* Force simulated actuator output to safe state */
    pwm_duty = 0;

    /* Safety output ON */
    HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_SET);
}


void clear_faults(void)
{
    current_fault = FAULT_NONE;
    current_state = STATE_NORMAL;

    sensor_task_enabled = 1;
    comm_task_enabled = 1;

    /* Keep actuator output safe after recovery */
    pwm_duty = 0;

    last_sensor_update_tick = HAL_GetTick();
    last_comm_update_tick = HAL_GetTick();

    /* Safety output OFF */
    HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);
}


void runtime_tasks_update(void)
{
    uint32_t now = HAL_GetTick();

    if ((now - last_control_tick) >= CONTROL_PERIOD_MS)
    {
        control_counter++;
        last_control_tick = now;
    }

    if (sensor_task_enabled && ((now - last_sensor_tick) >= SENSOR_PERIOD_MS))
    {
        sensor_counter++;
        last_sensor_tick = now;
        last_sensor_update_tick = now;
    }

    if (comm_task_enabled && ((now - last_comm_tick) >= COMM_PERIOD_MS))
    {
        comm_counter++;
        last_comm_tick = now;
        last_comm_update_tick = now;
    }
}


void supervisor_check(void)
{
    uint32_t now = HAL_GetTick();

    if (current_state == STATE_FAULT_LOCKOUT)
    {
        return;
    }

    if ((now - last_sensor_update_tick) > SENSOR_TIMEOUT_MS)
    {
        enter_fault(FAULT_SENSOR_TIMEOUT);
        return;
    }

    if ((now - last_comm_update_tick) > COMM_TIMEOUT_MS)
    {
        enter_fault(FAULT_COMM_TIMEOUT);
        return;
    }
}


void process_command(char *cmd)
{
    char response[160];

    cmd[strcspn(cmd, "\r\n")] = 0;

    while (*cmd == ' ')
    {
        cmd++;
    }

    int len = strlen(cmd);
    while (len > 0 && cmd[len - 1] == ' ')
    {
        cmd[len - 1] = '\0';
        len--;
    }

    if (strcmp(cmd, "PING") == 0)
    {
        uart_print("PONG\r\n");
    }
    else if (strcmp(cmd, "STATUS") == 0)
    {
        snprintf(response, sizeof(response),
                 "STATE=%s;FAULT=%s\r\n",
                 state_to_string(current_state),
                 fault_to_string(current_fault));

        uart_print(response);
    }
    else if (strcmp(cmd, "GET_COUNTERS") == 0)
    {
        snprintf(response, sizeof(response),
                 "CTRL=%lu;SENSOR=%lu;COMM=%lu\r\n",
                 (unsigned long)control_counter,
                 (unsigned long)sensor_counter,
                 (unsigned long)comm_counter);

        uart_print(response);
    }
    else if (strcmp(cmd, "DISABLE_SENSOR") == 0)
    {
        sensor_task_enabled = 0;
        uart_print("OK;SENSOR_TASK=DISABLED\r\n");
    }
    else if (strcmp(cmd, "ENABLE_SENSOR") == 0)
    {
        sensor_task_enabled = 1;
        last_sensor_update_tick = HAL_GetTick();
        uart_print("OK;SENSOR_TASK=ENABLED\r\n");
    }
    else if (strcmp(cmd, "DISABLE_COMM") == 0)
    {
        comm_task_enabled = 0;
        uart_print("OK;COMM_TASK=DISABLED\r\n");
    }
    else if (strcmp(cmd, "ENABLE_COMM") == 0)
    {
        comm_task_enabled = 1;
        last_comm_update_tick = HAL_GetTick();
        uart_print("OK;COMM_TASK=ENABLED\r\n");
    }
    else if (strcmp(cmd, "INJECT_DEADLINE") == 0)
    {
        enter_fault(FAULT_DEADLINE_MISS);

        snprintf(response, sizeof(response),
                 "FAULT_SET=%s;STATE=%s\r\n",
                 fault_to_string(current_fault),
                 state_to_string(current_state));

        uart_print(response);
    }
    else if (strcmp(cmd, "GET_OUTPUT") == 0)
    {
        GPIO_PinState led_state = HAL_GPIO_ReadPin(LD2_GPIO_Port, LD2_Pin);

        snprintf(response, sizeof(response),
                 "SAFETY_OUTPUT=%s\r\n",
                 (led_state == GPIO_PIN_SET) ? "ON" : "OFF");

        uart_print(response);
    }
    else if (strcmp(cmd, "GET_FAULT_LOG") == 0)
    {
        snprintf(response, sizeof(response),
                 "LAST_FAULT=%s;FAULT_COUNT=%lu\r\n",
                 fault_to_string(last_fault),
                 (unsigned long)fault_count);

        uart_print(response);
    }
    else if (strncmp(cmd, "SET_PWM", 7) == 0)
    {
        int requested_pwm = 0;

        if (sscanf(cmd, "SET_PWM %d", &requested_pwm) == 1)
        {
            if (requested_pwm < 0 || requested_pwm > 100)
            {
                uart_print("ERROR=PWM_RANGE\r\n");
            }
            else if (current_state == STATE_FAULT_LOCKOUT)
            {
                pwm_duty = 0;
                uart_print("ERROR=FAULT_LOCKOUT;PWM_DUTY=0\r\n");
            }
            else
            {
                set_pwm_output((uint8_t)requested_pwm);

                snprintf(response, sizeof(response),
                         "OK;PWM_DUTY=%u\r\n",
                         pwm_duty);

                uart_print(response);
            }
        }
        else
        {
            uart_print("ERROR=PWM_FORMAT\r\n");
        }
    }
    else if (strcmp(cmd, "GET_PWM") == 0)
    {
        snprintf(response, sizeof(response),
                 "PWM_DUTY=%u\r\n",
                 pwm_duty);

        uart_print(response);
    }
    else if (strcmp(cmd, "RESET_FAULT") == 0)
    {
        clear_faults();
        uart_print("OK;STATE=NORMAL;FAULT=NONE\r\n");
    }
    else if (strcmp(cmd, "HELP") == 0)
    {
        uart_print("COMMANDS:\r\n");
        uart_print("PING\r\n");
        uart_print("STATUS\r\n");
        uart_print("GET_COUNTERS\r\n");
        uart_print("DISABLE_SENSOR\r\n");
        uart_print("ENABLE_SENSOR\r\n");
        uart_print("DISABLE_COMM\r\n");
        uart_print("ENABLE_COMM\r\n");
        uart_print("INJECT_DEADLINE\r\n");
        uart_print("GET_OUTPUT\r\n");
        uart_print("GET_FAULT_LOG\r\n");
        uart_print("SET_PWM <0-100>\r\n");
        uart_print("GET_PWM\r\n");
        uart_print("RESET_FAULT\r\n");
    }
    else
    {
        current_fault = FAULT_INVALID_COMMAND;

        snprintf(response, sizeof(response),
                 "ERROR=INVALID_COMMAND;CMD=%s\r\n", cmd);

        uart_print(response);
    }
}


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
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */


  current_state = STATE_NORMAL;
  current_fault = FAULT_NONE;
  last_fault = FAULT_NONE;

  last_control_tick = HAL_GetTick();
  last_sensor_tick = HAL_GetTick();
  last_comm_tick = HAL_GetTick();

  last_sensor_update_tick = HAL_GetTick();
  last_comm_update_tick = HAL_GetTick();

  pwm_duty = 0;

  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  uart_print("READY\r\n");

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  char rx_buffer[64] = {0};
  uint8_t rx_index = 0;
  uint8_t ch;

  while (1)
  {
      runtime_tasks_update();
      supervisor_check();

      if (HAL_UART_Receive(&huart2, &ch, 1, 10) == HAL_OK)
      {
          if (ch == '\r' || ch == '\n')
          {
              if (rx_index > 0)
              {
                  rx_buffer[rx_index] = '\0';
                  process_command(rx_buffer);

                  memset(rx_buffer, 0, sizeof(rx_buffer));
                  rx_index = 0;
              }
          }
          else
          {
              if (rx_index < sizeof(rx_buffer) - 1)
              {
                  rx_buffer[rx_index++] = ch;
              }
              else
              {
                  memset(rx_buffer, 0, sizeof(rx_buffer));
                  rx_index = 0;
                  uart_print("ERROR=CMD_TOO_LONG\r\n");
              }
          }
      }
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

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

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
#ifdef USE_FULL_ASSERT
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
