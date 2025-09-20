# 🔧 การแก้ไข EC/PH และ Internal Fan ให้ส่งคำสั่งอัตโนมัติ

## 🎯 ปัญหาที่พบ

จาก Serial Monitor เห็นว่า:
1. **Internal Fan ไม่ทำงาน** - แม้ว่าจะอยู่ในช่วงเวลา 16:00-20:00 แต่ไม่มีการส่งคำสั่ง Ultra-Precise Timing ไป Mega
2. **EC/PH ไม่ทำงาน** - แสดงสถานะ "Can Start: NO" และไม่ส่งคำสั่งไป Mega

## 🔍 สาเหตุ

### Internal Fan:
- `fanCycleActive` เป็น static variable ที่ไม่ได้รีเซ็ตหลัง power recovery
- ระบบไม่เริ่ม cycle ใหม่เพราะ `fanCycleActive` ยังคงเป็น `true` จาก session ก่อนหน้า

### EC/PH:
- `lastECPHCycleMillis` ไม่ได้รีเซ็ตหลัง power recovery
- ทำให้เงื่อนไข `shouldStartImmediately` เป็น `false` เสมอ

## ✅ การแก้ไข

### 1. Internal Fan Fix:

**แก้ไขใน `executeControlLogic()`:**
```cpp
// 🔥 FIX: รีเซ็ต Internal Fan cycle state เมื่อได้รับคำสั่งใหม่
if (controlSettings.internal_fan_enabled && !fanCycleActive) {
    // รีเซ็ต cycle state เพื่อให้คำสั่งใหม่ทำงานทันที
    fanCycleStartTime = 0;
    fanOnPeriod = true; // เริ่มด้วย ON period
    fanCycleActive = false; // บังคับให้เริ่ม cycle ใหม่
    Serial.println("🔄 RESET: Internal Fan cycle state reset for new command");
}
```

**เพิ่มการส่งคำสั่ง Ultra-Precise Timing เมื่อเริ่ม cycle:**
```cpp
if (!fanCycleActive) {
    // เริ่ม cycle ใหม่ทันที
    fanCycleActive = true;
    fanCycleStartTime = currentTime;
    fanOnPeriod = true;
    
    // ส่งคำสั่ง Ultra-Precise Timing ไป Mega2560
    String timingCommand = "FAN_TIMING:K5," + String(controlSettings.internal_fan_delay_on) + "," + String(controlSettings.internal_fan_delay_off);
    Serial2.println(timingCommand);
    fan_internal_state = true;
    Serial.println("🌀 ULTRA-PRECISE: Internal Fan timing sent to Mega2560");
    
    // บันทึกคำสั่ง relay ล่าสุดสำหรับ Power Recovery
    saveLastRelayCommand(timingCommand);
}
```

### 2. EC/PH Fix:

**เพิ่ม global variables:**
```cpp
// ตัวแปรสำหรับ EC/PH Ultra-Precise Time Cycle
unsigned long lastECPHCycleMillis = 0;
bool ecphCycleActive = false;
```

**แก้ไขใน `restoreSystemAfterPowerRecovery()`:**
```cpp
// รีเซ็ตตัวแปร EC/PH cycle timing เพื่อให้เริ่มทำงานทันที
lastECPHCycleMillis = 0;
ecphCycleActive = false;
forceStartEcPhCycle = false;

Serial.println("   - lastECPHCycleMillis: 0 (บังคับให้เริ่ม EC/PH cycle ทันที)");
Serial.println("   - ecphCycleActive: false");
Serial.println("   - forceStartEcPhCycle: false");
```

**ลบ static declarations ที่ซ้ำ:**
```cpp
// ลบ static unsigned long lastECPHCycleMillis = 0; ใน executeControlLogic()
// ใช้ global variables แทน
```

## 🎯 ผลลัพธ์ที่คาดหวัง

หลังจากการแก้ไข:

### Internal Fan:
- ✅ จะเริ่ม cycle ทันทีเมื่ออยู่ในช่วงเวลา 16:00-20:00
- ✅ จะส่งคำสั่ง `FAN_TIMING:K5,delay_on,delay_off` ไป Mega
- ✅ จะแสดงข้อความ `🌀 ULTRA-PRECISE: Internal Fan timing sent to Mega2560`

### EC/PH:
- ✅ จะเริ่ม cycle ทันทีหลัง power recovery
- ✅ จะส่งคำสั่ง `PUMP_TIMING:EC,duration` หรือ `PUMP_TIMING:PH_ACID,duration` ไป Mega
- ✅ จะแสดงข้อความ `🚀 EC/PH Pump Command Sent to Mega`

## 📊 การทดสอบ

1. **รีเซ็ต ESP32** และดู Serial Monitor
2. **ตรวจสอบข้อความ:**
   - `🌀 ULTRA-PRECISE: Internal Fan timing sent to Mega2560` (ถ้าอยู่ในช่วงเวลา 16:00-20:00)
   - `🚀 EC/PH Pump Command Sent to Mega` (ถ้ามี EC/PH error)
3. **ตรวจสอบ Mega** ว่าทำงานตามคำสั่งที่ได้รับ

## 🔄 Power Recovery

ระบบจะทำงานอัตโนมัติหลังไฟกลับมา:
- Internal Fan จะเริ่มทำงานทันทีถ้าอยู่ในช่วงเวลา
- EC/PH จะเริ่ม cycle ทันทีถ้ามี error
- ไม่ต้องกดคำสั่งซ้ำอีก

---

**วันที่แก้ไข:** 2025-01-15  
**สถานะ:** ✅ แก้ไขเสร็จสิ้น  
**ไฟล์ที่แก้ไข:** `ESP32_S3/src/main.cpp`
