"""Compile the actual I2C/ADC modules against a host register model, without devices."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--work", type=Path, required=True)
    args = parser.parse_args()
    work = args.work.resolve()
    root = Path(__file__).resolve().parents[2]
    source = root / "SampleCode/Template/Project"
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vs = subprocess.check_output([str(vswhere), "-latest", "-products", "*", "-requires",
                                  "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
    if not vs:
        raise RuntimeError("MSVC C tools unavailable; host model NOT RUN")
    setup = Path(vs) / "Common7/Tools/VsDevCmd.bat"
    setup_command = f'call "{setup}" -no_logo -arch=x64 && set'
    environment_text = subprocess.check_output(f'cmd.exe /d /s /c "{setup_command}"', text=True)
    environment = os.environ.copy()
    for line in environment_text.splitlines():
        if "=" in line and not line.startswith("="):
            key, value = line.split("=", 1)
            environment[key] = value
    environment["TEMP"] = str(work)
    environment["TMP"] = str(work)
    shutil.copyfile(Path(__file__).with_name("mock_ml51.h"), work / "ML51.h")
    for name in ("i2c0_slave.h", "i2c1_master.h", "i2c_demo_config.h", "adc_monitor.h", "adc_math.h",
                 "I2C_master_driver.h", "i2c_master_demo.h", "i2c_bus_io.h", "i2c_log.h"):
        shutil.copyfile(source / name, work / name)
    for name in ("i2c0_slave.c", "i2c1_master.c", "adc_monitor.c", "main.c"):
        original = (source / name).read_text(encoding="ascii")
        transformed, count = re.subn(r"\binterrupt\s+(?:6|24|11|1)\b", "", original)
        if count != 1:
            raise RuntimeError(f"Unexpected ISR declaration count in {name}: {count}")
        (work / name).write_text(transformed, encoding="ascii")
    shutil.copyfile(source / "adc_math.c", work / "adc_math.c")
    for name in ("I2C_master_driver.c", "i2c_master_demo.c", "i2c_log.c"):
        shutil.copyfile(source / name, work / name)
    compiler = shutil.which("cl.exe", path=environment.get("Path", environment.get("PATH")))
    if not compiler:
        raise RuntimeError("cl.exe unavailable after VsDevCmd")
    guard = work / "clock-guard"
    guard.mkdir()
    original_config = (source / "i2c_demo_config.h").read_text(encoding="ascii")
    invalid_config, substitutions = re.subn(
        r"(#define\s+DEMO_ADC_SAMPLE_DIVIDER\s+)\(5U\)", r"\g<1>(4U)", original_config)
    if substitutions != 1:
        raise RuntimeError("Review the clock-guard fixture against the changed production configuration")
    (guard / "i2c_demo_config.h").write_text(invalid_config, encoding="ascii")
    (guard / "probe.c").write_text('#include "i2c_demo_config.h"\n', encoding="ascii")
    rejected = subprocess.run([compiler, "/nologo", "/EP", "/TC", str(guard / "probe.c")],
                              cwd=guard, env=environment, capture_output=True)
    if rejected.returncode == 0 or b"ADC acquisition clock exceeds" not in rejected.stderr + rejected.stdout:
        raise RuntimeError("The ADC clock guard did not reject the 1.5 MHz fixture")
    print("PASS ADC clock guard rejects a 1.5 MHz acquisition configuration", flush=True)
    log_guard = work / "log-guard"
    log_guard.mkdir()
    (log_guard / "i2c_demo_config.h").write_text(original_config, encoding="ascii")
    (log_guard / "probe.c").write_text('#include "i2c_demo_config.h"\n', encoding="ascii")
    rejected = subprocess.run([compiler, "/nologo", "/EP", "/TC", "/DDEMO_ADC_LOG_INTERVAL_MS=49",
                               str(log_guard / "probe.c")], cwd=log_guard, env=environment, capture_output=True)
    if rejected.returncode == 0 or b"ADC log interval must be" not in rejected.stderr + rejected.stdout:
        raise RuntimeError("The ADC log budget guard did not reject the 49 ms fixture")
    print("PASS ADC log budget guard rejects49 ms; accepted50/100 ms paths run below", flush=True)
    for interval in (100, 50):
        executable = work / f"main_console_{interval}.exe"
        command = [compiler, "/nologo", "/TC", "/W4", "/Od", f"/I{work}", f"/Fo{work}\\",
                   f"/DDEMO_ADC_LOG_INTERVAL_MS={interval}", f"/Fe{executable}",
                   str(Path(__file__).with_name("main_console_tests.c")),
                   "/link", "/INCREMENTAL:NO", "/MANIFEST:NO"]
        subprocess.run(command, cwd=work, env=environment, check=True, timeout=60)
        subprocess.run([str(executable)], cwd=work, env=environment, check=True, timeout=20)
    for checksum, single_master in ((0, 1), (1, 1), (0, 0), (1, 0)):
        executable = work / (("i2c_state_tests.exe" if checksum == 0 else "i2c_checksum_tests.exe")
                             if single_master else f"i2c_multimaster_{checksum}.exe")
        command = [compiler, "/nologo", "/TC", "/W4", "/Od", f"/I{work}", f"/Fo{work}\\",
                   f"/DI2C_MASTER_RX_CHECKSUM_ENABLE={checksum}",
                   f"/DDEMO_I2C1_SINGLE_MASTER={single_master}", f"/Fe{executable}",
                   str(work / "i2c0_slave.c"), str(work / "i2c1_master.c"),
                   str(work / "I2C_master_driver.c"), str(work / "i2c_master_demo.c"),
                   str(Path(__file__).with_name("i2c_state_tests.c")),
                   str(Path(__file__).with_name("i2c_packet_tests.c")),
                   str(Path(__file__).with_name("i2c_recovery_tests.c")),
                   str(Path(__file__).with_name("i2c_log_tests.c")),
                   str(Path(__file__).with_name("mock_i2c_lines.c")),
                   "/link", "/INCREMENTAL:NO", "/MANIFEST:NO"]
        subprocess.run(command, cwd=work, env=environment, check=True, timeout=60)
        subprocess.run([str(executable)], cwd=work, env=environment, check=True, timeout=20)
    for adc8 in (0, 1):
        for shift in (2, 0):
            executable = work / f"adc_state_tests_{adc8}_{shift}.exe"
            # The pointer-to-int cast models a valid 16-bit C51 XDATA address.
            # Its host address is never dereferenced through the simulated ADC BA registers.
            adc_command = [compiler, "/nologo", "/TC", "/W4", "/Od", "/wd4311", "/wd4302",
                           f"/DDEMO_ADC8_ENABLE={adc8}", f"/DDEMO_ADC_IIR_SHIFT={shift}",
                           f"/I{work}", f"/Fo{work}\\", f"/Fe{executable}",
                           str(work / "adc_math.c"), str(Path(__file__).with_name("adc_state_tests.c")),
                           "/link", "/INCREMENTAL:NO", "/MANIFEST:NO"]
            subprocess.run(adc_command, cwd=work, env=environment, check=True, timeout=60)
            subprocess.run([str(executable)], cwd=work, env=environment, check=True, timeout=20)


if __name__ == "__main__":
    main()
