cmake_minimum_required(VERSION 3.20)

set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake)

project(jjsynth C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()
set(CMAKE_C_FLAGS_DEBUG "-Og -g3")
set(CMAKE_C_FLAGS_RELEASE "-O2 -g")

set(LIB ${CMAKE_CURRENT_SOURCE_DIR}/../lib)
set(DEVICE ${LIB}/cmsis-device-g4)
set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/STM32G431xB_FLASH.ld)

set(TINYUSB ${LIB}/tinyusb/src)

set(APP_SOURCES
  src/main.c
  src/clock.c
  src/usb.c
  src/usb_descriptors.c
  src/midi.c
  src/synth.c
  src/audio.c
)

add_executable(jjsynth.elf
  ${APP_SOURCES}
  ${DEVICE}/Source/Templates/system_stm32g4xx.c
  ${DEVICE}/Source/Templates/gcc/startup_stm32g431xx.s
  ${TINYUSB}/tusb.c
  ${TINYUSB}/common/tusb_fifo.c
  ${TINYUSB}/device/usbd.c
  ${TINYUSB}/class/midi/midi_device.c
  ${TINYUSB}/portable/st/stm32_fsdev/dcd_stm32_fsdev.c
  ${TINYUSB}/portable/st/stm32_fsdev/fsdev_common.c
)

target_include_directories(jjsynth.elf PRIVATE
  src
  ${DEVICE}/Include
  ${LIB}/CMSIS_6/CMSIS/Core/Include
  ${TINYUSB}
)

target_compile_definitions(jjsynth.elf PRIVATE
  STM32G431xx
  HSE_VALUE=8000000U
)

# The startup file, ST's system file and TinyUSB aren't ours, so only warn on
# our code
set_source_files_properties(${APP_SOURCES} PROPERTIES
  COMPILE_OPTIONS "-Wall;-Wextra;-Werror=implicit-function-declaration"
)

target_link_options(jjsynth.elf PRIVATE
  -T${LINKER_SCRIPT}
  -Wl,-Map=jjsynth.map,--cref
  -Wl,--print-memory-usage
)
target_link_libraries(jjsynth.elf PRIVATE m)
set_target_properties(jjsynth.elf PROPERTIES LINK_DEPENDS ${LINKER_SCRIPT})

add_custom_command(TARGET jjsynth.elf POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O binary jjsynth.elf jjsynth.bin
  COMMAND ${CMAKE_SIZE} jjsynth.elf
)
