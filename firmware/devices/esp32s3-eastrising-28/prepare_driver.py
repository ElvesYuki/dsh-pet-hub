"""Prepare manufacturer display functions only, using the original archive as input."""
from hashlib import sha256
from pathlib import Path
import re
import sys
from zipfile import ZipFile

archive, target = map(Path, sys.argv[1:])
digest = "5c87aa9fe3252099ba8d82b61e72c2bf6a3889d32862639108bb00513b75d24d"
if sha256(archive.read_bytes()).hexdigest() != digest:
    sys.exit("Unexpected tutorial ZIP. Check the release and pin mappings before updating.")

target.mkdir(parents=True, exist_ok=True)
with ZipFile(archive) as source:
    for name in ("LCD.cpp", "LCD.h", "SSD2828.h"):
        data = source.read(f"ER-TFT028-2-6318_ESP32_Tutorial/CTP_test/{name}")
        text = data.decode("latin-1").replace("\r\n", "\n")
        text = text.replace('"Arduino.h"', '"display_io.h"').replace("#include <SPI.h>", "")
        pins = {"LCM_CS": 13, "LCM_RESET": 1, "SPI_CS": 6, "SPI_RST": 7,
                "SPI_DI": 4, "SPI_CLK": 12}
        for signal, pin in pins.items():
            text = re.sub(rf"(?m)^(#define[ \t]+{signal}[ \t]+)\d+", rf"\g<1>{pin}", text)
        if name == "LCD.cpp":
            text = text.replace("SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));", "")
            text = text.replace("SPI.begin();", "trial_display_bus_init();")
            text = text.replace("SPI.transfer(value)", "trial_display_transfer(value)")
        if name == "SSD2828.h":
            # The bridge receives width and height as low byte then high byte.
            for dimension in ("hsize", "vsize"):
                text = text.replace(f"SPI_WriteData({dimension});", f"SPI_WriteData({dimension} & 0xff);")
        (target / name).write_text(text, encoding="utf-8")
