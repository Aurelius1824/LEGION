#!/usr/bin/env bash
# Set SDK (SimpleLink F2 8.33.00.16), SYSCONFIG (sysconfig_cli.sh) and add
# Arm GNU 12.3.Rel1 to PATH. Run from an extracted project with bash build.sh.
set -eu
cd "$(dirname "$0")"
: "${SDK:?Use the absolute SDK root}" "${SYSCONFIG:?Set the SysConfig CLI path}"
name=INA226_LaunchPad
# Optional shunt override, for example: SHUNT_MOHM=30 bash build.sh
extra=()
if [[ -n "${SHUNT_MOHM:-}" ]]; then
    [[ "$SHUNT_MOHM" =~ ^[1-9][0-9]{0,4}$ ]] || exit 2
    extra+=("-DSHUNT_MOHM=$SHUNT_MOHM")
    name="INA226_LaunchPad_${SHUNT_MOHM}mOhm"
fi
mkdir -p build
cd build
rm -f "$name.elf" "$name.hex"
"$SYSCONFIG" --compiler gcc --product "$SDK/.metadata/product.json" --output . ../launchpad.syscfg
# Match launchpad.syscfg here. AJ's PCB uses SCL 18, SDA 20, TX 24 and RX 25.
for pin in 'I2C_0_SCL 4' 'I2C_0_SDA 5' 'UART2_0_TX 13' 'UART2_0_RX 12'; do
    grep -Fx "#define CONFIG_GPIO_$pin" ti_drivers_config.h
done
flags=(-mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard)
rtos="$SDK/source/third_party/freertos"
objs=()
for src in ../INA226_LaunchPad.c ti_devices_config.c ti_drivers_config.c ti_freertos_config.c ti_freertos_portable_config.c; do
    obj=$(basename "$src" .c).o
    objs+=("$obj")
    arm-none-eabi-gcc "${flags[@]}" "${extra[@]}" -D_REENT_SMALL -I. @ti_utils_build_compiler.opt \
      -I"$SDK/source" -I"$SDK/kernel/freertos" -I"$SDK/source/ti/posix/gcc" \
      -I"$rtos/include" -I"$rtos/portable/GCC/ARM_CM33_NTZ/non_secure" \
      -std=c11 -Wall -O2 -g -ffunction-sections -fdata-sections --specs=nano.specs \
      -fdebug-prefix-map="$SDK"=SimpleLink -fdebug-prefix-map="$PWD"=. -c "$src" -o "$obj"
done
arm-none-eabi-gcc "${flags[@]}" "${objs[@]}" -Wl,-T,../cc13x4_cc26x4_freertos.lds \
    -Wl,-Map,"$name.map" -L"$SDK/source" ti_utils_build_linker.cmd.genlibs \
    -nostartfiles -static -Wl,--gc-sections -lgcc -lc -lm --specs=nano.specs -o "$name.elf"
arm-none-eabi-size "$name.elf"
arm-none-eabi-objcopy -O ihex "$name.elf" "$name.hex"
