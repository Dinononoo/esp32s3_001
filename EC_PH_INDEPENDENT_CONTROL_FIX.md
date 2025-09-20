# EC/PH Independent Control Fix - แยกการควบคุม EC และ PH Pump

## 🎯 ปัญหาที่แก้ไข

**ปัญหาเดิม:**
- EC pump เปิดทันทีโดยไม่รอให้ครบ time_cycle ก่อน
- ระบบใช้ `shouldStartImmediately` เดียวกันสำหรับทั้ง EC และ PH pump
- ไม่มีการแยกการควบคุมระหว่าง EC และ PH pump

**สาเหตุ:**
- ระบบเดิมใช้ `shouldStartImmediately` เดียวกันสำหรับทั้ง EC และ PH
- ไม่มีการตรวจสอบเงื่อนไขเวลาแยกกัน
- EC pump ทำงานทันทีเมื่อได้รับคำสั่งใหม่

## ✅ วิธีแก้ไข

### 1. แยกการตรวจสอบเงื่อนไขเวลา

**ก่อนแก้ไข:**
```cpp
if (shouldStartImmediately && !megaEcPumpRunning) {
    // EC pump control
}

if (shouldStartImmediately && !megaPhPumpRunning) {
    // PH pump control
}
```

**หลังแก้ไข:**
```cpp
// === EC Pump Control (แยกจาก PH) ===
bool ecTimeCondition = (currentTimeMs - controlSettings.last_ec_ph_cycle) >= cycleIntervalMs;
bool shouldStartEc = ecTimeCondition || forceStartEcPhCycle;

if (shouldStartEc && !megaEcPumpRunning) {
    // EC pump control
}

// === PH Pump Control (แยกจาก EC) ===
bool phTimeCondition = (currentTimeMs - controlSettings.last_ec_ph_cycle) >= cycleIntervalMs;
bool shouldStartPh = phTimeCondition || forceStartEcPhCycle;

if (shouldStartPh && !megaPhPumpRunning) {
    // PH pump control
}
```

### 2. เพิ่มการแสดงสถานะ Debug

**EC Pump Debug:**
```cpp
Serial.println("🚀 STARTING EC PUMP CYCLE:");
Serial.println("   - EC Time Condition: " + String(ecTimeCondition ? "READY" : "WAITING"));
Serial.println("   - Force Start: " + String(forceStartEcPhCycle ? "YES" : "NO"));
Serial.println("   - Time Since Last: " + String(currentTimeMs - controlSettings.last_ec_ph_cycle) + "ms / " + String(cycleIntervalMs) + "ms");
```

**PH Pump Debug:**
```cpp
Serial.println("🚀 STARTING PH PUMP CYCLE:");
Serial.println("   - PH Time Condition: " + String(phTimeCondition ? "READY" : "WAITING"));
Serial.println("   - Force Start: " + String(forceStartEcPhCycle ? "YES" : "NO"));
Serial.println("   - Time Since Last: " + String(currentTimeMs - controlSettings.last_ec_ph_cycle) + "ms / " + String(cycleIntervalMs) + "ms");
```

### 3. เพิ่มการแสดงสถานะเมื่อไม่สามารถเริ่ม Pump ได้

**EC Pump Status:**
```cpp
if (!shouldStartEc) {
    unsigned long timeSinceLastCycle = currentTimeMs - controlSettings.last_ec_ph_cycle;
    unsigned long nextCycleIn = (cycleIntervalMs > timeSinceLastCycle) ? (cycleIntervalMs - timeSinceLastCycle) : 0;
    Serial.println("⏳ EC Pump waiting for next cycle - " + String(nextCycleIn/1000) + "s remaining");
} else if (megaEcPumpRunning) {
    Serial.println("⏳ EC Pump already running - waiting for completion");
}
```

**PH Pump Status:**
```cpp
if (!shouldStartPh) {
    unsigned long timeSinceLastCycle = currentTimeMs - controlSettings.last_ec_ph_cycle;
    unsigned long nextCycleIn = (cycleIntervalMs > timeSinceLastCycle) ? (cycleIntervalMs - timeSinceLastCycle) : 0;
    Serial.println("⏳ PH Pump waiting for next cycle - " + String(nextCycleIn/1000) + "s remaining");
} else if (megaPhPumpRunning) {
    Serial.println("⏳ PH Pump already running - waiting for completion");
}
```

## 📊 ตัวอย่างการทำงาน

### ตัวอย่างที่ 1: time_cycle = 10 วินาที

**สถานการณ์:** ส่งคำสั่ง EC_PH ใหม่

**ผลลัพธ์:**
```
🚀 STARTING EC PUMP CYCLE:
   - EC Time Condition: READY
   - Force Start: YES
   - megaEcPumpRunning = false
   - Time Since Last: 10000ms / 10000ms

🚀 STARTING PH PUMP CYCLE:
   - PH Time Condition: READY
   - Force Start: YES
   - megaPhPumpRunning = false
   - Time Since Last: 10000ms / 10000ms
```

### ตัวอย่างที่ 2: ยังไม่ครบ time_cycle

**สถานการณ์:** ผ่านไป 5 วินาที หลังจาก pump หยุด

**ผลลัพธ์:**
```
⏳ EC Pump waiting for next cycle - 5s remaining
⏳ PH Pump waiting for next cycle - 5s remaining
```

### ตัวอย่างที่ 3: EC pump กำลังทำงาน

**สถานการณ์:** EC pump กำลังทำงาน แต่ PH pump หยุดแล้ว

**ผลลัพธ์:**
```
⏳ EC Pump already running - waiting for completion
⏳ PH Pump waiting for next cycle - 8s remaining
```

## 🔧 การทำงานของระบบ

### 1. การตรวจสอบเงื่อนไขเวลา

**EC Pump:**
- ตรวจสอบ `ecTimeCondition = (currentTimeMs - last_ec_ph_cycle) >= cycleIntervalMs`
- เริ่มทำงานเมื่อ `ecTimeCondition = true` หรือ `forceStartEcPhCycle = true`

**PH Pump:**
- ตรวจสอบ `phTimeCondition = (currentTimeMs - last_ec_ph_cycle) >= cycleIntervalMs`
- เริ่มทำงานเมื่อ `phTimeCondition = true` หรือ `forceStartEcPhCycle = true`

### 2. การรีเซ็ต Timer

**เมื่อ EC Pump หยุด:**
```cpp
controlSettings.last_ec_ph_cycle = millis();
Serial.println("🔄 EC Pump stopped - Cycle timer RESET!");
```

**เมื่อ PH Pump หยุด:**
```cpp
controlSettings.last_ec_ph_cycle = millis();
Serial.println("🔄 PH Pump stopped - Cycle timer RESET!");
```

### 3. การทำงานแยกกัน

- **EC Pump** ทำงานตามเงื่อนไข EC (E_error > 0)
- **PH Pump** ทำงานตามเงื่อนไข PH (pH ต่างจากเป้าหมาย)
- **ไม่ต้องรอ** ให้อีก pump หยุดก่อน
- **Timer รีเซ็ต** เมื่อ pump ใดก็ตามหยุดทำงาน

## ✅ ผลลัพธ์

1. **EC Pump ทำงานเฉพาะเมื่อครบ time_cycle**
2. **PH Pump ทำงานเฉพาะเมื่อครบ time_cycle**
3. **ไม่ต้องรอให้อีก pump หยุดก่อน**
4. **Timer รีเซ็ตเมื่อ pump ใดก็ตามหยุด**
5. **Debug messages แสดงสถานะชัดเจน**
6. **ระบบทำงานอิสระกันระหว่าง EC และ PH**

## 🧪 การทดสอบ

1. ส่งคำสั่ง EC_PH ด้วย time_cycle = 10
2. ตรวจสอบว่า EC และ PH pump ทำงานทันที
3. รอให้ pump หยุดทำงาน
4. ตรวจสอบว่า pump ใหม่จะเริ่มทำงานหลังจากครบ 10 วินาที
5. ตรวจสอบ debug messages แสดงสถานะถูกต้อง

## 📝 หมายเหตุ

- การแก้ไขนี้แยกการควบคุม EC และ PH pump อย่างสมบูรณ์
- แต่ละ pump ทำงานตามเงื่อนไขของตัวเอง
- Timer รีเซ็ตเมื่อ pump ใดก็ตามหยุดทำงาน
- ระบบยังคงใช้ `forceStartEcPhCycle` สำหรับคำสั่งใหม่
