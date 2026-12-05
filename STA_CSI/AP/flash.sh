. $HOME/esp/esp-idf/export.sh
idf.py --version
idf.py fullclean
idf.py build
idf.py -p /dev/ttyUSB0 flash 

