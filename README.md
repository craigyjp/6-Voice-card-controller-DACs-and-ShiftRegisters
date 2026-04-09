# 6 voice card MIDI to CV voltage converter

This code runs on an XIAO Seed RA4M1 board and controls 3 DACs and 3 shift registers to generate control voltages.

The DACs are 8 channel DAC8568 16 bit DACs and provide 0-5V which is scaled to 2V and 3.3V where needed.

The 3 shift registers provide switched output for filter selection etc.
