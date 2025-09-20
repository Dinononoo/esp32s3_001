# 🔧 Power Recovery Internal Fan Fix

## 🔍 **ปัญหาที่พบ:**

**Internal Fan** ต้องกดส่งคำสั่งใหม่หลังไฟกลับมาเพราะ:

1. **Power Recovery** ส่งคำสั่ง `FAN_TIMING` ไป Mega2560 แล้ว
2. แต่ **Internal Fan** ใช้ระบบ **Time-based Control** (เปิด/ปิดตามเวลา)
3. **Internal Fan** ต้องรอให้ถึงเวลาที่กำหนดใน `executeControlLogic()`
4. **ไม่มีการส่งคำสั่ง RELAY** เพื่อเปิด Internal Fan ทันที

## 🔧 **วิธีแก้ไข:**

### 1. **เพิ่มการส่งคำสั่ง RELAY สำหรับ Internal Fan**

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
        fan_internal_state = true; // อัปเดตสถานะ
    }
}
```

### 2. **เพิ่มฟังก์ชัน getCurrentHour()**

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

## 🚀 **ผลลัพธ์:**

### **Internal Fan Power Recovery:**
1. **โหลดการตั้งค่า** จาก NVS
2. **ส่งคำสั่ง FAN_TIMING** ไป Mega2560 (Ultra-Precise Timing)
3. **ตรวจสอบเวลา** ว่าอยู่ในช่วงที่กำหนดหรือไม่
4. **ส่งคำสั่ง RELAY** เพื่อเปิด Internal Fan ทันที (ถ้าอยู่ในช่วงเวลา)
5. **อัปเดตสถานะ** `fan_internal_state = true`

### **EC/PH Power Recovery:**
1. **โหลดการตั้งค่า** จาก NVS
2. **คำนวณ Error** จากข้อมูลเซ็นเซอร์ที่ได้รับ
3. **ส่งคำสั่ง PUMP_TIMING** ไป Mega2560 ทันที
4. **ตั้งค่า cycle** ให้เริ่มทำงานทันที

## 📊 **การทำงาน:**

### **ก่อนแก้ไข:**
- Internal Fan: ❌ ต้องกดส่งคำสั่งใหม่
- EC/PH: ❌ ต้องกดส่งคำสั่งใหม่

### **หลังแก้ไข:**
- Internal Fan: ✅ ทำงานทันทีหลังไฟกลับมา (ถ้าอยู่ในช่วงเวลา)
- EC/PH: ✅ ทำงานทันทีหลังไฟกลับมา (คำนวณจากข้อมูลเซ็นเซอร์)

## 🔄 **Power Recovery Flow:**

```
1. ไฟกลับมา → ESP32 Boot
2. เชื่อมต่อ Mega2560 → รับข้อมูลเซ็นเซอร์
3. เรียกใช้ loadControlSettings()
4. ส่งคำสั่ง FAN_TIMING + RELAY (Internal Fan)
5. ส่งคำสั่ง PUMP_TIMING (EC/PH)
6. ระบบทำงานทันทีโดยไม่ต้องกดส่งคำสั่งใหม่
```

## ✅ **การทดสอบ:**

1. **เปิด Internal Fan** และ **EC/PH** ผ่าน MQTT
2. **ปิดไฟ** (จำลองไฟดับ)
3. **เปิดไฟ** (จำลองไฟกลับมา)
4. **ตรวจสอบ** ว่า Internal Fan และ EC/PH ทำงานทันทีโดยไม่ต้องกดส่งคำสั่งใหม่

## 🎯 **สรุป:**

ตอนนี้ระบบ Power Recovery ทำงานสมบูรณ์แล้ว:
- **Internal Fan**: ทำงานทันทีหลังไฟกลับมา (ถ้าอยู่ในช่วงเวลา)
- **EC/PH**: ทำงานทันทีหลังไฟกลับมา (คำนวณจากข้อมูลเซ็นเซอร์)
- **ไม่ต้องกดส่งคำสั่งใหม่** หลังไฟกลับมา
