# 🧪 ทดสอบระบบ Persistent Storage

## 📋 วิธีการทดสอบ

### 1. ทดสอบการบันทึกข้อมูล
```bash
# ส่งคำสั่ง MQTT เพื่อตั้งค่า Internal Fan
mosquitto_pub -h 13.236.84.137 -p 1883 -u wasuMQTT -P 123456789Za -t "cabinets/cab_tok_001/control" -m '{
  "command": "Internal_cooling_fan",
  "value": {
    "on": 8.5,
    "off": 20.5,
    "delay_on": 1800,
    "delay_off": 900
  }
}'
```

### 2. ตรวจสอบการบันทึก
ดูใน Serial Monitor ว่ามีข้อความ:
```
💾 Control settings saved to persistent storage
💾 Settings automatically saved to persistent storage
```

**หมายเหตุ**: ระบบจะบันทึกเฉพาะเมื่อมีคำสั่งใหม่ส่งมาเท่านั้น ไม่บันทึกซ้ำเมื่อโหลดข้อมูล

### 3. ทดสอบการโหลดข้อมูลหลัง Reset
1. Reset ESP32 (กดปุ่ม Reset หรือไฟดับ)
2. ดูใน Serial Monitor ว่ามีข้อความ:
```
📂 Control settings loaded from persistent storage:
   Internal Fan: ON
   External Fan: OFF
   Light: OFF
   CO2: OFF
   EC/PH: OFF
   Cooling: OFF
🔄 System will continue with saved settings after reset/power loss
```

### 4. ทดสอบการทำงานต่อเนื่อง
หลังจาก reset ระบบควรทำงานตามการตั้งค่าที่บันทึกไว้โดยอัตโนมัติ

## 🔍 ข้อมูลที่บันทึก

### Internal Fan Settings
- `int_fan_enabled`: เปิด/ปิด
- `int_fan_on_hour`: เวลาเปิด (ชั่วโมง.นาที)
- `int_fan_off_hour`: เวลาปิด (ชั่วโมง.นาที)
- `int_fan_delay_on`: ระยะเวลาเปิด (วินาที)
- `int_fan_delay_off`: ระยะเวลาปิด (วินาที)

### External Fan Settings
- `ext_fan_enabled`: เปิด/ปิด
- `ext_fan_on_temp`: อุณหภูมิเปิด (°C)
- `ext_fan_off_temp`: อุณหภูมิปิด (°C)

### Light Settings
- `light_enabled`: เปิด/ปิด
- `light_on_hour`: เวลาเปิด (ชั่วโมง.นาที)
- `light_off_hour`: เวลาปิด (ชั่วโมง.นาที)
- `light_on_when`: เปิดเมื่อแสงน้อย (lux)
- `light_off_when`: ปิดเมื่อแสงมาก (lux)

### CO2 Settings
- `co2_enabled`: เปิด/ปิด
- `co2_on_hour`: เวลาเปิด (ชั่วโมง.นาที)
- `co2_off_hour`: เวลาปิด (ชั่วโมง.นาที)
- `co2_on_ppm`: เปิดเมื่อ CO2 น้อย (ppm)
- `co2_off_ppm`: ปิดเมื่อ CO2 มาก (ppm)
- `co2_interval`: ช่วงเวลาตรวจสอบ (วินาที)
- `co2_duration`: ระยะเวลาเปิด (วินาที)

### EC/PH Settings
- `ec_ph_enabled`: เปิด/ปิด
- `ec_ph_time_cycle`: รอบเวลาตรวจสอบ (วินาที)
- `target_ec`: ค่า EC เป้าหมาย
- `kof_ec`: ค่า Kof EC
- `target_ph`: ค่า PH เป้าหมาย
- `kof_ph`: ค่า Kof PH
- `agitator_delay`: ระยะเวลาปั๊มกวนสาร (มิลลิวินาที)
- `last_ec_ph_cycle`: เวลารอบล่าสุด (มิลลิวินาที)
- `ph_pump_type`: ประเภทปั๊ม PH ("ACID" หรือ "BASE")

### Cooling Settings
- `cooling_enabled`: เปิด/ปิด
- `cooling_on_temp`: อุณหภูมิเปิด (°C)
- `cooling_off_temp`: อุณหภูมิปิด (°C)

### Circulation Pump Settings
- `circulation_enabled`: เปิด/ปิด

### Water Level Check Settings
- `water_level_check_enabled`: เปิด/ปิด

## ✅ ผลลัพธ์ที่คาดหวัง

1. **การบันทึก**: เฉพาะเมื่อได้รับคำสั่ง MQTT ใหม่เท่านั้น ระบบจะบันทึกการตั้งค่าลง NVS
2. **การโหลด**: หลัง reset/ไฟดับ ระบบจะโหลดการตั้งค่าที่บันทึกไว้และทำงานต่อเนื่อง
3. **การทำงาน**: ระบบจะทำงานตามการตั้งค่าที่บันทึกไว้โดยไม่ต้องส่งคำสั่งใหม่
4. **ประสิทธิภาพ**: ไม่บันทึกซ้ำเมื่อโหลดข้อมูลหรือเมื่อไม่มีคำสั่งใหม่

## 🚨 หมายเหตุ

- ข้อมูลจะถูกเก็บใน NVS (Non-Volatile Storage) ของ ESP32
- ข้อมูลจะไม่หายไปแม้เมื่อไฟดับหรือ reset
- ระบบจะทำงานอัตโนมัติตามการตั้งค่าที่บันทึกไว้
- สามารถส่งคำสั่งใหม่เพื่ออัปเดตการตั้งค่าได้ตลอดเวลา
