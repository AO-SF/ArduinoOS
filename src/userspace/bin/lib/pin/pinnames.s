; Tables mapping Arduino pin names to the kernel's pin numbers (see src/kernel/pins.h - tests/checkpintable checks they match)

const pinNamesAnalogueCount 16
db pinNamesAnalogueArray 40,41,42,43,44,45,46,47,80,81,82,83,84,85,86,87 ; A0-A15

const pinNamesDigitalCount 54
db pinNamesDigitalArray 32,33,36,37,53,35,59,60,61,62,12,13,14,15,73,72,57,56,27,26,25,24,0,1,2,3,4,5,6,7,23,22,21,20,19,18,17,16,31,50,49,48,95,94,93,92,91,90,89,88,11,10,9,8 ; D0-D53
