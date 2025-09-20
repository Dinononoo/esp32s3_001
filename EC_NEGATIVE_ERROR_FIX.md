# EC Negative Error Fix - แก้ไขการจัดการ E_error ติดลบ

## ปัญหาที่พบ
ในโค้ดเดิมมีการคำนวณ `E_error = target_ec - ecValue` แต่จัดการเฉพาะกรณี `E_error > 0` เท่านั้น ไม่ได้จัดการกรณี `E_error < 0` (ติดลบ)

## การวิเคราะห์ E_error
- **E_error = target_ec - ecValue**
- **E_error > 0**: เป้าหมายสูงกว่าค่าที่วัดได้ → ต้องเติมปุ๋ย (EC ต่ำเกินไป)
- **E_error < 0**: เป้าหมายต่ำกว่าค่าที่วัดได้ → ไม่ต้องเติมปุ๋ย (EC สูงเกินไป)
- **E_error = 0**: เป้าหมายเท่ากับค่าที่วัดได้ → ไม่ต้องเติมปุ๋ย (EC ถูกต้อง)

## การแก้ไข

### 1. ส่วน EC Control หลัก (บรรทัด 711-745)
```cpp
if (E_error > 0) {
    // E_error > 0: เป้าหมายสูงกว่าค่าที่วัดได้ → ต้องเติมปุ๋ย
    unsigned long ecPumpDuration = (unsigned long)(E_error * controlSettings.kof_ec * 1000);
    // เปิดปั๊ม EC
} else if (E_error < 0) {
    // E_error < 0: เป้าหมายต่ำกว่าค่าที่วัดได้ → EC สูงเกินไป ไม่ต้องเติมปุ๋ย
    Serial.println("⚠️ EC Level Too High - No fertilizer needed");
} else {
    // E_error = 0: เป้าหมายเท่ากับค่าที่วัดได้ → ไม่ต้องเติมปุ๋ย
    Serial.println("✅ EC Level Perfect - No fertilizer needed");
}
```

### 2. ส่วน Power Recovery (บรรทัด 2922-2937)
```cpp
if (E_error > 0) {
    // E_error > 0: เป้าหมายสูงกว่าค่าที่วัดได้ → ต้องเติมปุ๋ย
    // ส่งคำสั่งปั๊ม EC
} else if (E_error < 0) {
    // E_error < 0: เป้าหมายต่ำกว่าค่าที่วัดได้ → EC สูงเกินไป ไม่ต้องเติมปุ๋ย
    Serial.println("⚠️ EC Level Too High - No fertilizer needed after recovery");
} else {
    // E_error = 0: เป้าหมายเท่ากับค่าที่วัดได้ → ไม่ต้องเติมปุ๋ย
    Serial.println("✅ EC Level Perfect - No fertilizer needed after recovery");
}
```

## ผลลัพธ์
- **ป้องกันการเติมปุ๋ยเมื่อ EC สูงเกินไป**: เมื่อ E_error ติดลบ ระบบจะไม่เปิดปั๊ม EC
- **แสดงข้อความแจ้งเตือนที่ชัดเจน**: แยกข้อความสำหรับแต่ละกรณี
- **ความปลอดภัยสูงขึ้น**: ป้องกันการเติมปุ๋ยเกินความจำเป็น
- **การทำงานที่สมเหตุสมผล**: ระบบจะทำงานตามหลักการควบคุมที่ถูกต้อง

## ตัวอย่างการทำงาน
- **Target EC = 2.2, Current EC = 1.8** → E_error = +0.4 → ต้องเติมปุ๋ย
- **Target EC = 2.2, Current EC = 2.5** → E_error = -0.3 → ไม่ต้องเติมปุ๋ย (EC สูงเกินไป)
- **Target EC = 2.2, Current EC = 2.2** → E_error = 0.0 → ไม่ต้องเติมปุ๋ย (EC ถูกต้อง)

## วันที่แก้ไข
2024-12-19
