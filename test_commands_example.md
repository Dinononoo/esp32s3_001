# ตัวอย่างการทดสอบคำสั่งควบคุมระบบ EC/PH และ CO2

## คำสั่งควบคุม EC/PH

### Topic: `cabinets/cab_tok_001/control`

### Payload ตัวอย่าง:
```json
{
  "command": "EC_PH",
  "value": {
    "time_cycle": 60,
    "EC": 400,
    "KofEC": 10,
    "PH": 8,
    "KofPH": 1,
    "AgitatorPump_delay": 3600000,
    "ph_pump_type": "ACID"
  },
  "timestamp": "2025-01-01T16:01:47.501Z"
}
```

### ผลลัพธ์ที่คาดหวัง:
- ระบบจะทำการคำนวณเวลาการทำงานของปั๊ม EC และ PH
- **ปั๊ม EC (K7)**: หาก EC ปัจจุบัน < 400, จะเปิดปั๊มเป็นเวลา `(400 - EC_ปัจจุบัน) × 10` วินาที
- **ปั๊ม PH (K6)**: หาก PH ปัจจุบัน > 8 (สำหรับ ACID), จะเปิดปั๊มเป็นเวลา `|PH_ปัจจุบัน - 8| × 1` วินาที
- แต่ละปั๊มจะทำงานแยกอิสระและปิดตามเวลาที่คำนวณได้แม่นยำ

---

## คำสั่งควบคุม Light + CO2

### Topic: `cabinets/cab_tok_001/control`

### Payload ตัวอย่าง:
```json
{
  "command": "light_co2",
  "value": {
    "on": 12,
    "off": 6,
    "co2_on": 10000,
    "co2_off": 15000,
    "light_on_when": 10000,
    "light_off_when": 15000,
    "co2_interval": 10,
    "co2_duration": 5
  },
  "timestamp": "2025-01-01T16:11:24.600Z"
}
```

### ผลลัพธ์ที่คาดหวัง:
- **ไฟ (K1)**: เปิดในช่วง 12:00-06:00 น. และเมื่อแสงต่ำกว่า 10,000 lux
- **CO2 (K8)**: ทำงานแบบ cycle ทุก 10 วินาที เปิด 5 วินาที ปิด 5 วินาที
- CO2 จะทำงานเฉพาะเมื่อไฟเปิดและพัดลมระบายอากาศปิด
- CO2 จะหยุดทำงานเมื่อค่า CO2 สูงกว่า 15,000 ppm

---

## การตรวจสอบสถานะ

### ข้อมูลที่จะได้รับใน MQTT Topic: `cabinets/cab_tok_001/data`

```json
{
  "K6_Pump_AB": "on",
  "K7_Light": "on", 
  "K8_Pump_ACID": "on",
  "K5_Co2": "on",
  "EC_Pump_Timing": {
    "elapsed": 15,
    "remaining": 25,
    "total_duration": 40
  },
  "PH_Pump_Timing": {
    "elapsed": 8,
    "remaining": 12,
    "total_duration": 20,
    "type": "ACID"
  },
  "CO2_Cycle": {
    "enabled": true,
    "interval": 10,
    "duration": 5,
    "active": true,
    "currently_on": true,
    "elapsed": 3,
    "remaining": 2,
    "next_cycle_in": 7
  },
  "timestamp": 1735747200
}
```

---

## ข้อดีของระบบใหม่

1. **ความแม่นยำ**: ใช้ Unix timestamp แทน millis() เพื่อความแม่นยำในการจับเวลา
2. **การทำงานแยกอิสระ**: แต่ละปั๊มทำงานแยกกันและปิดตามเวลาที่คำนวณ
3. **ไม่ปิดพร้อมกัน**: ปั๊ม EC และ PH จะปิดตามเวลาของตัวเอง ไม่รบกวนกัน
4. **CO2 Cycle ที่แม่นยำ**: CO2 ทำงานตาม interval และ duration ที่กำหนดอย่างแม่นยำ
5. **การรีเซ็ตอัตโนมัติ**: เมื่อได้รับคำสั่งใหม่ ระบบจะรีเซ็ตสถานะเดิมก่อนเริ่มใหม่
6. **ข้อมูล Timing แบบเรียลไทม์**: สามารถตรวจสอบสถานะและเวลาที่เหลือของแต่ละอุปกรณ์ได้

---

## การทดสอบ

### ขั้นตอนการทดสอบ:

1. **ส่งคำสั่ง EC/PH**: ดูว่าปั๊มทำงานตามเวลาที่คำนวณหรือไม่
2. **ส่งคำสั่ง Light+CO2**: ดูว่า CO2 ทำงานแบบ cycle ตามที่กำหนดหรือไม่
3. **ตรวจสอบ Timing**: ดูข้อมูล timing ใน MQTT data topic
4. **ทดสอบการรีเซ็ต**: ส่งคำสั่งใหม่ขณะที่ปั๊มกำลังทำงาน ดูว่ารีเซ็ตและเริ่มใหม่หรือไม่

### Log ที่ควรเห็นใน Serial Monitor:

```
🧪 EC/PH Cycle Started (Real Time)
   Target EC: 400.0, Current EC: 250.0
   Target PH: 8.0, Current PH: 9.2
   Cycle interval: 60 seconds

🧪 EC Pump Scheduled:
   Error: 150.0 µS/cm
   Duration: 1500 seconds
   Start time: 1735747200 (Unix timestamp)
   Will stop at: 1735748700 (Unix timestamp)

🧪 PH Acid Pump Scheduled:
   PH Error: 1.2
   Duration: 1 seconds  
   Start time: 1735747200 (Unix timestamp)
   Will stop at: 1735747201 (Unix timestamp)

🌱 CO2 Cycle Started - Interval: 10s, Duration: 5s
   Next cycle will start at: 1735747210 (Unix timestamp)
```
