call  D:\ProgramFiles\Lenovo\Espressif4.2\frameworks\esp-idf-v4.2.5\export.bat
call idf.py -p COM12 monitor |grep serial_num |tee D:\esp\esp_csipostback_data\CSI_SN_AP4.csv