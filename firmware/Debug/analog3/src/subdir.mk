################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
CPP_SRCS += \
../analog3/src/analog3.cpp \
../analog3/src/stream.cpp 

OBJS += \
./analog3/src/analog3.o \
./analog3/src/stream.o 

CPP_DEPS += \
./analog3/src/analog3.d \
./analog3/src/stream.d 


# Each subdirectory must supply rules for building sources it contributes
analog3/src/%.o analog3/src/%.su analog3/src/%.cyclo: ../analog3/src/%.cpp analog3/src/subdir.mk
	arm-none-eabi-g++ "$<" -mcpu=cortex-m0plus -std=gnu++14 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32C092xx -c -I../Core/Inc -I../analog3/include -I../Drivers/STM32C0xx_HAL_Driver/Inc -I../Drivers/STM32C0xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32C0xx/Include -I../Drivers/CMSIS/Include -O0 -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti -fno-use-cxa-atexit -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfloat-abi=soft -mthumb -o "$@"

clean: clean-analog3-2f-src

clean-analog3-2f-src:
	-$(RM) ./analog3/src/analog3.cyclo ./analog3/src/analog3.d ./analog3/src/analog3.o ./analog3/src/analog3.su ./analog3/src/stream.cyclo ./analog3/src/stream.d ./analog3/src/stream.o ./analog3/src/stream.su

.PHONY: clean-analog3-2f-src

