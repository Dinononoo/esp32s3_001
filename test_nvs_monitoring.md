# 📊 ทดสอบการทำงานของ NVS (Non-Volatile Storage)

## 🔍 **การแสดงผลใน Serial Monitor**

ตอนนี้ระบบจะแสดงการทำงานของ NVS ใน Serial Monitor ดังนี้:

### **1. เมื่อเริ่มต้นระบบ (Setup)**
```
🔄 Loading settings from NVS...
📂 Control settings loaded from persistent storage:
   Internal Fan: OFF
   External Fan: OFF
   Light: OFF
   CO2: OFF
   EC/PH: OFF
   Cooling: OFF
📊 NVS Load Details:
   Internal Fan: OFF (ON: 8.00h, OFF: 20.00h)
   External Fan: OFF (ON: 28.0°C, OFF: 25.0°C)
   Light: OFF (ON: 12.00h, OFF: 13.00h)
   CO2: OFF (ON: 6.00h, OFF: 18.00h)
   EC/PH: OFF (EC: 2.2, PH: 6.0)
   Cooling: OFF (ON: 25.0°C, OFF: 22.0°C)
🔄 System will continue with saved settings after reset/power loss
```

### **2. เมื่อส่งคำสั่งใหม่**
```
✅ Processing control command from correct topic: cabinets/cab_tok_001/control
✅ Updated Internal Fan Settings - ON: 8.50h, OFF: 20.50h
🔄 Settings changed - saving to NVS...
💾 Control settings saved to persistent storage
📊 NVS Save Details:
   Internal Fan: ON (ON: 8.50h, OFF: 20.50h)
   External Fan: OFF (ON: 28.0°C, OFF: 25.0°C)
   Light: OFF (ON: 12.00h, OFF: 13.00h)
   CO2: OFF (ON: 6.00h, OFF: 18.00h)
   EC/PH: OFF (EC: 2.2, PH: 6.0)
   Cooling: OFF (ON: 25.0°C, OFF: 22.0°C)
💾 Settings automatically saved to persistent storage
```

### **3. เมื่อไม่มีคำสั่งใหม่**
```
ℹ️ No settings changes detected - skipping NVS save
```

### **4. เมื่อระบบทำงาน (Execute Control Logic)**
```
Internal fan enabled
📊 NVS Data: ON=8.50h, OFF=20.50h
🕐 Time Conversion Debug:
   ON: 8.50 → 8h 50m → 530.0 min
   OFF: 20.50 → 20h 50m → 1250.0 min
```

## 🧪 **การทดสอบ**

### **1. ทดสอบการบันทึกข้อมูล**
```bash
mosquitto_pub -h 13.236.84.137 -p 1883 -u wasuMQTT -P 123456789Za -t "cabinets/cab_tok_001/control" -m '{
  "command": "Internal_cooling_fan",
  "value": {
    "on": 8.50,
    "off": 20.50,
    "delay_on": 1800,
    "delay_off": 900
  }
}'
```

**ผลลัพธ์ที่คาดหวัง:**
- ระบบจะแสดง "🔄 Settings changed - saving to NVS..."
- ระบบจะแสดง "💾 Control settings saved to persistent storage"
- ระบบจะแสดงรายละเอียดข้อมูลที่บันทึก

### **2. ทดสอบการโหลดข้อมูลหลัง Reset**
1. Reset ESP32 (กดปุ่ม Reset หรือไฟดับ)
2. ดู Serial Monitor ว่ามีข้อความ:
   - "🔄 Loading settings from NVS..."
   - "📂 Control settings loaded from persistent storage"
   - "📊 NVS Load Details:" พร้อมข้อมูลที่โหลดได้

### **3. ทดสอบการทำงานต่อเนื่อง**
หลัง reset ระบบควรแสดง:
- "📊 NVS Data: ON=8.50h, OFF=20.50h"
- ระบบจะทำงานตามการตั้งค่าที่บันทึกไว้

## 📋 **ข้อมูลที่แสดงใน NVS**

### **Internal Fan Settings**
- `int_fan_enabled`: เปิด/ปิด
- `int_fan_on_hour`: เวลาเปิด (ชั่วโมง.นาที)
- `int_fan_off_hour`: เวลาปิด (ชั่วโมง.นาที)
- `int_fan_delay_on`: ระยะเวลาเปิด (วินาที)
- `int_fan_delay_off`: ระยะเวลาปิด (วินาที)

### **External Fan Settings**
- `ext_fan_enabled`: เปิด/ปิด
- `ext_fan_on_temp`: อุณหภูมิเปิด (°C)
- `ext_fan_off_temp`: อุณหภูมิปิด (°C)

### **Light Settings**
- `light_enabled`: เปิด/ปิด
- `light_on_hour`: เวลาเปิด (ชั่วโมง.นาที)
- `light_off_hour`: เวลาปิด (ชั่วโมง.นาที)
- `light_on_when`: เปิดเมื่อแสงน้อย (lux)
- `light_off_when`: ปิดเมื่อแสงมาก (lux)

### **CO2 Settings**
- `co2_enabled`: เปิด/ปิด
- `co2_on_hour`: เวลาเปิด (ชั่วโมง.นาที)
- `co2_off_hour`: เวลาปิด (ชั่วโมง.นาที)
- `co2_on_ppm`: เปิดเมื่อ CO2 น้อย (ppm)
- `co2_off_ppm`: ปิดเมื่อ CO2 มาก (ppm)

### **EC/PH Settings**
- `ec_ph_enabled`: เปิด/ปิด
- `target_ec`: ค่า EC เป้าหมาย
- `target_ph`: ค่า PH เป้าหมาย
- `kof_ec`: ค่า Kof EC
- `kof_ph`: ค่า Kof PH

### **Cooling Settings**
- `cooling_enabled`: เปิด/ปิด
- `cooling_on_temp`: อุณหภูมิเปิด (°C)
- `cooling_off_temp`: อุณหภูมิปิด (°C)

## ✅ **ผลลัพธ์ที่คาดหวัง**

1. **การบันทึก**: ระบบจะแสดงรายละเอียดข้อมูลที่บันทึกใน NVS
2. **การโหลด**: ระบบจะแสดงรายละเอียดข้อมูลที่โหลดจาก NVS
3. **การทำงาน**: ระบบจะแสดงข้อมูลจาก NVS เมื่อทำงาน
4. **การตรวจสอบ**: สามารถดูได้ว่าข้อมูลถูกบันทึกและโหลดถูกต้องหรือไม่

## 🚨 **หมายเหตุ**

- ข้อมูลจะถูกเก็บใน NVS (Non-Volatile Storage) ของ ESP32
- ข้อมูลจะไม่หายไปแม้เมื่อไฟดับหรือ reset
- ระบบจะแสดงการทำงานของ NVS ใน Serial Monitor
- สามารถตรวจสอบได้ว่าข้อมูลถูกบันทึกและโหลดถูกต้องหรือไม่
