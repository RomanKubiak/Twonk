#!/bin/bash

DAY=$(date -d yesterday +%Y%m%d)
ffmpeg -i /media/usb1/motion/${DAY}-timelapse.mpg \
  -c:v libx264 -crf 20 -preset slow -vf format=yuv420p \
  /media/usb1/motion/${DAY}.mp4 && rm /media/usb1/motion/${DAY}-timelapse.mpg
  