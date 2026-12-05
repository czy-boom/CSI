. $HOME/esp/esp-idf/export.sh
idf.py fullclean
idf.py build
#idf.py -p /dev/ttyUSB1 flash monitor |grep serial_num |tee -a ../CSI_STA.txt
idf.py -p /dev/ttyUSB1 flash monitor |grep serial_num |tee -a ../CSI_STA.txt


