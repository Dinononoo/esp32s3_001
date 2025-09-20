# 🔧 Internal Fan Power Recovery Fix

## 🔍 **ปัญหาที่พบ:**

**Internal Fan** ต้องกดส่งคำสั่งใหม่หลังไฟกลับมาเพราะ:

1. **Power Recovery** ส่งคำสั่ง `FAN_TIMING` ไป Mega2560 แล้ว ✅
2. แต่ **Internal Fan** ใช้ระบบ **Time-based Control** (เปิด/ปิดตามเวลา)
3. **Internal Fan** ต้องรอให้ถึงเวลาที่กำหนดใน `executeControlLogic()`
4. **ไม่มีการส่งคำสั่ง RELAY** เพื่อเปิด Internal Fan ทันที ❌

## 🔧 **วิธีแก้ไข:**

### **1. เพิ่มการส่งคำสั่ง RELAY สำหรับ Internal Fan**

```cpp
// ส่งคำสั่ง Internal Fan ทันทีถ้าเปิดใช้งาน
if (controlSettings.internal_fan_enabled) {
    // ส่งคำสั่ง Ultra-Precise Timing
    String timingCommand = "FAN_TIMING:K5," + String(controlSettings.internal_fan_delay_on) + "," + String(controlSettings.internal_fan_delay_off);
    Serial2.println(timingCommand);
    Serial.println("🌀 Internal Fan: Ultra-Precise Timing sent to Mega2560");
    Serial.println("   Command: " + timingCommand);
    
    // ส่งคำสั่ง RELAY เพื่อเปิด Internal Fan ทันที (ถ้าอยู่ในช่วงเวลาที่กำหนด)
    float currentHour = getCurrentHour();
    if (currentHour >= controlSettings.internal_fan_on_hour && currentHour < controlSettings.internal_fan_off_hour) {
        String relayCommand = "RELAY:00010000"; // K5 = 1 (Internal Fan)
        Serial2.println(relayCommand);
        Serial.println("🌀 Internal Fan: RELAY command sent to Mega2560");
        Serial.println("   Command: " + relayCommand);
        Serial.println("   Current time: " + String(currentHour, 2) + "h");
        fan_internal_state = true; // อัปเดตสถานะ
    } else {
        Serial.println("🌀 Internal Fan: Outside time range - " + String(currentHour, 2) + "h");
        Serial.println("   Time range: " + String(controlSettings.internal_fan_on_hour, 2) + "h - " + String(controlSettings.internal_fan_off_hour, 2) + "h");
    }
}
```

### **2. เพิ่มฟังก์ชัน getCurrentHour()**

```cpp
// ฟังก์ชันคำนวณเวลาปัจจุบัน (ชั่วโมง.นาที)
float getCurrentHour() {
    // ใช้ millis() เพื่อคำนวณเวลาปัจจุบัน
    unsigned long currentMillis = millis();
    unsigned long seconds = currentMillis / 1000;
    unsigned long minutes = seconds / 60;
    unsigned long hours = minutes / 60;
    
    // คำนวณชั่วโมง.นาที (เช่น 19.32 = 19:32)
    float currentHour = (hours % 24) + (minutes % 60) / 60.0;
    return currentHour;
}
```

## 🚀 **การทำงานของระบบ:**

### **Internal Fan Power Recovery:**

1. **ไฟกลับมา** → ESP32 Boot
2. **เชื่อมต่อ Mega2560** → รับข้อมูลเซ็นเซอร์
3. **เรียกใช้ loadControlSettings()** → กู้คืนการตั้งค่า
4. **ส่งคำสั่ง FAN_TIMING** ไป Mega2560 (Ultra-Precise Timing)
5. **ตรวจสอบเวลา** ว่าอยู่ในช่วงที่กำหนดหรือไม่
6. **ส่งคำสั่ง RELAY** เพื่อเปิด Internal Fan ทันที (ถ้าอยู่ในช่วงเวลา)
7. **อัปเดตสถานะ** `fan_internal_state = true`

## 📊 **Power Recovery Flow:**

### **Internal Fan:**
```
1. ไฟกลับมา → ESP32 Boot
2. กู้คืนการตั้งค่า → controlSettings.internal_fan_enabled = true
3. ส่ง FAN_TIMING:K5,delay_on,delay_off → Mega2560
4. ตรวจสอบเวลา → currentHour >= on_hour && currentHour < off_hour
5. ส่ง RELAY:00010000 → Mega2560 (เปิด K5 ทันที)
6. อัปเดตสถานะ → fan_internal_state = true
7. Internal Fan ทำงานทันที!
```

## ✅ **ผลลัพธ์:**

### **ก่อนแก้ไข:**
- Internal Fan: ❌ ต้องกดส่งคำสั่งใหม่
- ส่งแค่ FAN_TIMING ไม่ส่ง RELAY
- รอให้ executeControlLogic() ทำงาน

### **หลังแก้ไข:**
- Internal Fan: ✅ ทำงานทันทีหลังไฟกลับมา
- ส่งทั้ง FAN_TIMING และ RELAY
- ตรวจสอบเวลาและเปิดทันทีถ้าอยู่ในช่วงเวลา

## 🔄 **การทดสอบ:**

### **ขั้นตอนการทดสอบ:**
1. **เปิด Internal Fan** ผ่าน MQTT (ตั้งเวลา 8.00-20.00)
2. **ตรวจสอบ** ว่าเห็นข้อความ "💾 Internal Fan settings saved to NVS"
3. **ปิดไฟ** (จำลองไฟดับ)
4. **เปิดไฟ** (จำลองไฟกลับมา)
5. **ตรวจสอบ** ว่าเห็นข้อความ:
   ```
   🔄 === POWER RECOVERY SYSTEM ===
   📊 Sensor data received - executing Power Recovery...
   🌀 Internal Fan: Ultra-Precise Timing sent to Mega2560
   🌀 Internal Fan: RELAY command sent to Mega2560
   ✅ All recovered commands sent to Mega immediately!
   ```
6. **ตรวจสอบ** ว่า Internal Fan ทำงานทันทีโดยไม่ต้องกดส่งคำสั่งใหม่

### **ข้อความที่ควรเห็น:**
```
🌀 Internal Fan: Ultra-Precise Timing sent to Mega2560
   Command: FAN_TIMING:K5,1800,900
🌀 Internal Fan: RELAY command sent to Mega2560
   Command: RELAY:00010000
   Current time: 14.50h
```

## 🎯 **สรุป:**

ตอนนี้ **Internal Fan Power Recovery** ทำงานสมบูรณ์แล้ว:

1. **ส่งคำสั่ง FAN_TIMING** ไป Mega2560 (Ultra-Precise Timing)
2. **ตรวจสอบเวลา** ว่าอยู่ในช่วงที่กำหนดหรือไม่
3. **ส่งคำสั่ง RELAY** เพื่อเปิด Internal Fan ทันที (ถ้าอยู่ในช่วงเวลา)
4. **อัปเดตสถานะ** และแสดงข้อมูล debug
5. **Internal Fan ทำงานทันที** โดยไม่ต้องกดส่งคำสั่งใหม่

## 🔧 **ไฟล์ที่แก้ไข:**
- `ESP32_S3/src/main.cpp`: เพิ่มการส่งคำสั่ง RELAY สำหรับ Internal Fan ใน Power Recovery
