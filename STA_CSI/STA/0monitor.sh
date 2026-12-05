. $HOME/esp/esp-idf/export.sh

idf.py -p /dev/ttyUSB0 monitor |grep serial_num |tee ../CSI_STA.csv
