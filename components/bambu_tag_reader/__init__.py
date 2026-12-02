"""Reads Bambu Lab spool tags through a PN532 that ESPHome's stock driver owns.

Bambu spool tags are Mifare Classic 1K with every sector locked by a key
derived from the tag's own UID, which the stock ``pn532`` component cannot do.
This component adds that one capability without touching the stock driver: it
is a second SPI device on the same CS pin as a stock ``pn532_spi`` reader, and
speaks just enough of the PN532 frame protocol (from NXP's UM0701-02 manual) to
re-select the tag, authenticate with the derived keys and read five blocks.

It depends only on ESPHome's public SPI device API, never on the internals of
the ``pn532`` component, so upstream refactors of that component cannot break
it. Call ``read_os1()`` from the stock reader's ``on_tag`` automation, while
the tag is still in the field.
"""

import esphome.codegen as cg
from esphome.components import spi
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.core import CORE

DEPENDENCIES = ["spi"]
MULTI_CONF = True

# Not re-exported by esphome.const; matches esphome/components/spi/__init__.py.
CONF_RELEASE_DEVICE = "release_device"

bambu_tag_reader_ns = cg.esphome_ns.namespace("bambu_tag_reader")
BambuTagReader = bambu_tag_reader_ns.class_("BambuTagReader", cg.Component, spi.SPIDevice)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(BambuTagReader),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(spi.spi_device_schema(cs_pin_required=True))
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await spi.register_spi_device(var, config)
    # ESP-IDF allows at most 6 software-CS devices per SPI host. Four stock
    # readers plus four of these would be 8, so by default these attach to the
    # bus only for the length of each transfer and never hold a slot between
    # tag reads. Can still be set explicitly in YAML.
    if CORE.is_esp32 and CONF_RELEASE_DEVICE not in config:
        cg.add(var.set_release_device(True))
