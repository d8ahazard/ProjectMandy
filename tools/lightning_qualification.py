"""Pinned, offline-reviewed coordinate lightning request and consumer.

The argument is a packed vector in two 64-bit cells. Two forwarders preserve
it. The weather request stores that vector and sets a one-shot location flag.
The weather update reads the position in its directed branch. These spans
do not prove a visible bolt, damage, fire or a particular weather condition.
"""
from camera_aim_qualification import SPANS as _CAMERA

SPANS=tuple(row for row in _CAMERA if row[0] in (
    'PLAYER_PED_ID','DOES_ENTITY_EXIST','GET_ENTITY_MODEL')) + (
    ('_FORCE_LIGHTNING_FLASH_AT_COORDS',0x3e84760,2,83,'8d1ca9dc6be423abb116103bbd50e86dc9b4299233adc07a7a3efab4566b2ed2'),
    ('lightning-coordinate-forward',0x3eb3930,None,28,'77dc0f9667695cdae122b55a19bf3ecbf7da73c2a7b651331ce75156b6234e42'),
    ('lightning-weather-forward',0x23722a0,None,28,'3fc0a761e26062572980a041f06f4b851908398d8e7b4bbcd607bce845fc7de0'),
    ('lightning-weather-request',0x3387990,None,53,'141366af84de1dfdda01b6beab20cffee27b11308ab19726a6eaa27e6cf1782d'),
    ('lightning-weather-consumer',0x335ffe0,None,1589,'fe499e22b736d6c2a0d14df22958a7a61bb7148ee405ed89c7a445e8d2a938ac'),
)
