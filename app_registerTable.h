
//info: this file is part of bootloader. 
//originally in the application bootloader final app


// Empty: the applications are out of the build (os_code/applications/_deprecated).
// A new app adds its register_xxx(); line here, with its extern declaration.
#define App_reg_table

#define Register_appTable() \
    do { \
        ESP_LOGE(TAG, "registering application table from app_registerTable.h"); \
        App_reg_table \
    } while(0)
