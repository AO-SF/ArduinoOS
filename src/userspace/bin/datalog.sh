#!/bin/sh

# Data logger: logs temperature and humidity to the SD card (mounted at /media/sd, e.g. by sdmount)
# and serves a chart of them on the web (see man 7 sdcard). To run it at boot, add to /etc/startup
# (after sdmount): sh /media/sd/extras/datalog.sh NETWORK PASSWORD

# WiFi module in slot 1, then join the network
hwreg 1 winc1500 D22 D23 D24 D25
wifi 1 $1 $2

# Sample every 60 seconds (replace 'fake' with the DHT22's slot once registered, e.g. 2 after
# hwreg 2 dht22 D31 D32)
dhtlog fake /media/sd/log.csv 60 &

# Serve the chart on port 80
httpd 1 /media/sd/extras/www > /dev/null &
