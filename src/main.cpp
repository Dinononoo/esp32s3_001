 #include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <BeeNeXT.h>
#include <Preferences.h>

// ข้อมูล WiFi และ MQTT
const char* ssid = "5TH MEETING 03 (2.4G)";      
const char* password = "";    
const char* mqtt_server = "13.236.84.137";
const int mqtt_port = 1883;
const char* mqtt_username = "wasuMQTT";
const char* mqtt_password = "123456789Za";

WiFiClient espClient;
PubSubClient client(espClient);

const char* cabinetId = "cab_tok_001";
char topic_control[50];
DynamicJsonDocument doc(8192);  // เพิ่มขนาดเป็น 8192 เผื่อมีข้อมูลมาก

// กำหนดขา GPIO สำหรับ ESP32-S3-DevKitC-1
// ปรับให้ตรงกับการเชื่อมต่อจริงตามที่ระบุ
// *** หมายเหตุ: ESP32-S3 ไม่ได้ควบคุม relay โดยตรง แต่ส่งคำสั่งผ่าน UART ไปยัง Mega ***
// GPIO pins เหล่านี้สำหรับการควบคุมอุปกรณ์อื่นๆ (ถ้ามี) หรือสำหรับอนาคต
int ecPumpPin = 4;         // สำรอง (ไม่ใช้ในระบบปัจจุบัน)
int phPumpPin = 5;         // สำรอง (ไม่ใช้ในระบบปัจจุบัน)
int agitatorPumpPin = 6;   // สำรอง (ไม่ใช้ในระบบปัจจุบัน)
int fan_internal_pin = 7;  // สำรอง (ไม่ใช้ในระบบปัจจุบัน)
int fan_external_pin = 8;  // สำรอง (ไม่ใช้ในระบบปัจจุบัน)
int light_pin = 14;        // สำรอง (ไม่ใช้ในระบบปัจจุบัน)
int co2_pin = 19;          // สำรอง (ไม่ใช้ในระบบปัจจุบัน)
int cooling_pump_pin = 21; // สำรอง (ไม่ใช้ในระบบปัจจุบัน)

// ขา Serial2 สำหรับเชื่อมต่อกับ Arduino Mega (ตามที่ระบุ)
// ESP32-S3 GPIO17 (TX2) -> Arduino Mega RX2 (ขา 17)
// ESP32-S3 GPIO18 (RX2) -> Arduino Mega TX2 (ขา 16)
#define RXD2 18  // GPIO18 บน ESP32-S3 รับข้อมูลจาก Arduino Mega TX2 (ขา 16)
#define TXD2 17  // GPIO17 บน ESP32-S3 ส่งข้อมูลไป Arduino Mega RX2 (ขา 17)

// ตัวแปรสำหรับการจัดการเวลาแบบ non-blocking
unsigned long currentMillis;  // เก็บเวลาในขณะนี้
unsigned long mqttReconnectInterval = 2000;  // เวลาที่จะหน่วงการลองเชื่อมต่อใหม่ (ในมิลลิวินาที)

// ตัวแปรสำหรับปั๊มกวนสาร
unsigned long agitatorPumpStartTime = 0;  // เวลาที่เริ่มทำงานของปั๊มกวนสาร
unsigned long agitatorPumpDelay = 3600000;  // ระยะเวลาที่ปั๊มจะทำงาน (1 ชั่วโมง เป็นค่าเริ่มต้น)
bool agitatorPumpRunning = false;  // สถานะการทำงานของปั๊มกวนสาร

// ตัวแปรสำหรับปั๊ม EC
unsigned long ecPumpStartTime = 0;  // เวลาเริ่มทำงานของปั๊ม EC
unsigned long ecPumpDuration = 0;   // ระยะเวลาที่ปั๊ม EC จะทำงาน (คำนวณจากค่าผิดพลาด * kofec)
bool ecPumpRunning = false;         // สถานะการทำงานของปั๊ม EC

// ตัวแปรสำหรับปั๊ม PH
unsigned long phPumpStartTime = 0;  // เวลาเริ่มทำงานของปั๊ม PH
unsigned long phPumpDuration = 0;   // ระยะเวลาที่ปั๊ม PH จะทำงาน (คำนวณจากค่าผิดพลาด * kofph)
bool phPumpRunning = false;         // สถานะการทำงานของปั๊ม PH

bool receivedData = false; // ตรวจสอบว่าได้รับข้อมูลจาก MQTT แล้วหรือยัง

// เพิ่มตัวแปรสำหรับเก็บค่า timestamp
unsigned long unixTimestamp = 0;
unsigned long timeOnly = 0;

// ตัวแปรสำหรับเก็บค่าเซ็นเซอร์ (จากบอร์ด Arduino Mega)
int co2Value = 0;
float airHumidity = 0.0;
float airTemperature = 0.0;
float waterPH = 0.0;
float ecValue = 0.0;
float waterTemperature = 0.0;
unsigned long lightValue = 0;
int waterLevel = 0;

// ตัวแปรสำหรับเก็บค่าจาก PZEM-004T
float voltage = 0.0;
float current = 0.0;
float power = 0.0;
float energy = 0.0;
float frequency = 0.0;
float pf = 0.0;

bool hasNewSensorData = false;  // ตัวแปรสำหรับติดตามว่ามีข้อมูลใหม่จาก Arduino Mega หรือไม่

//ตัวแปรอัตราการไหลของน้ำ
float flowRate1 = 0.0, flowRate2 = 0.0, flowRate3 = 0.0;
float totalLiters1 = 0.0, totalLiters2 = 0.0, totalLiters3 = 0.0;

// เพิ่มตัวแปรสำหรับตรวจสอบการสื่อสารกับ Mega
unsigned long lastMegaComm = 0;
bool megaConnected = false;

// === MUTUAL RESET SYSTEM ===
#define MEGA_RESET_PIN 4     // GPIO 4 → Mega2560 RESET (Pin 1)
#define MEGA_STATUS_PIN 5    // GPIO 5 ← Mega2560 Digital 5 (ถ้าต้องการ)

// === MUTUAL RESET VARIABLES ===
unsigned long lastMegaHeartbeat = 0;
unsigned long lastHeartbeatSent = 0;
const unsigned long HEARTBEAT_INTERVAL = 10000;  // 10 วินาที
const unsigned long HEARTBEAT_TIMEOUT = 15000;   // 15 วินาที timeout

// ตัวแปรสำหรับกำหนดเวลาในการรับข้อมูลจาก Arduino Mega
unsigned long lastMegaDataCheckTime = 0;
const unsigned long megaDataCheckInterval = 10; // ตรวจสอบข้อมูลทุก 10ms (เร็วมาก)

// ตัวแปรสำหรับกำหนดเวลาในการส่งข้อมูล MQTT
unsigned long lastSensorPublishTime = 0;
const unsigned long sensorPublishInterval = 500; // ส่งข้อมูลทุก 500ms (เร็วขึ้นสำหรับ BeeNeXT)

// ตัวแปรสำหรับการล็อกและแสดงผลสถานะ
bool debugEnabled = false;  // ปิดการแสดงข้อความดีบักเพื่อความเร็ว
unsigned long lastStatusPrint = 0;
const unsigned long statusPrintInterval = 60000;  // แสดงสถานะทุก 1 นาที (ลดลงจาก 30 วินาที)

// เพิ่มตัวแปรสำหรับการร้องขอข้อมูล
unsigned long lastDataRequestTime = 0;
const unsigned long dataRequestInterval = 1000;  // ร้องขอข้อมูลทุก 1 วินาที (ลดลงจาก 500ms)

// ตัวแปรสำหรับ BeeNeXT display update
unsigned long lastBeeNeXTUpdateTime = 0;
const unsigned long beeNeXTUpdateInterval = 50;  // อัพเดตจอทุก 50ms (เร็วมากสำหรับเรียลไทม์)
bool beeNeXTConnected = false;

// ตัวแปรสำหรับ BeeNeXT optimization
struct BeeNeXTData {
    bool hasNewData = false;
    float co2 = 0;
    unsigned long light = 0;
    float ec = 0;
    int waterLevel = 0;
    float airTemp = 0;
    float airHumidity = 0;
    float waterTemp = 0;
    float ph = 0;
    float voltage = 0;
    float current = 0;
    float power = 0;
    float flow1 = 0;
    float flow2 = 0;
    float flow3 = 0;
} beeNeXTData, lastBeeNeXTData;

bool beeNeXTDataChanged = false;

// Forward declarations สำหรับ BeeNeXT functions
void updateBeeNeXTData();
void sendToBeeNeXTOptimized();
void sendToBeeNeXTBatch();
void sendToBeeNeXTDirect();

// Forward declarations สำหรับ Power Recovery functions
void saveControlSettings();
void loadControlSettings();

// ตัวแปรสำหรับ BeeNeXT batch processing (ลบออกเพราะย้ายไปด้านบนแล้ว)

// เพิ่มตัวแปรสำหรับเก็บสถานะอุปกรณ์
bool fan_internal_state = false;
bool fan_external_state = false;
bool light_state = false;
bool co2_state = false;
bool cooling_pump_state = false;

// ตัวแปรสำหรับติดตามสถานะปั๊มจาก Mega Ultra-Precise Timing
bool megaEcPumpRunning = false;
bool megaPhPumpRunning = false;

// ตัวแปรสำหรับ Force Start EC/PH Cycle
bool forceStartEcPhCycle = false;

// ตัวแปรสำหรับสถานะ EC/PH Cycle (ย้ายมาเป็น global เพื่อให้เข้าถึงได้จากหลายฟังก์ชัน)
bool ecphCycleActive = false;

// ตัวแปรสำหรับรีเซ็ต Internal Fan cycle state
bool internalFanCycleReset = false;

// ตัวแปรสำหรับติดตามการส่งคำสั่ง Internal Fan
bool fanTimingSent = false;
unsigned long fanTimingSentTime = 0; // เวลาที่ส่งคำสั่ง Internal Fan

// ตัวแปรสำหรับ NVS (Non-Volatile Storage) - Power Recovery System
Preferences preferences;
const char* NVS_NAMESPACE = "hydroponics";

// เพิ่มตัวแปรสำหรับเก็บการตั้งค่าการควบคุมจาก MQTT
struct ControlSettings {
    // Internal Fan Settings
    bool internal_fan_enabled = false;
    float internal_fan_on_hour = 8.0;    // รองรับชั่วโมง.นาที (เช่น 19.32 = 19:32)
    float internal_fan_off_hour = 20.0;  // รองรับชั่วโมง.นาที (เช่น 23.42 = 23:42)
    unsigned long internal_fan_delay_on = 1800;  // วินาที
    unsigned long internal_fan_delay_off = 900;  // วินาที
    
    // External Fan Settings
    bool external_fan_enabled = false;
    float external_fan_on_temp = 28.0;
    float external_fan_off_temp = 25.0;
    
    // Light Settings
    bool light_enabled = false;
    float light_on_hour = 12.0;    // รองรับชั่วโมง.นาที (เช่น 19.32 = 19:32)
    float light_off_hour = 13.0;   // รองรับชั่วโมง.นาที (เช่น 23.42 = 23:42)
    unsigned long light_on_when = 5000;   // lux
    unsigned long light_off_when = 15000; // lux
    
    // CO2 Settings
    bool co2_enabled = false;
    float co2_on_hour = 6.0;     // รองรับชั่วโมง.นาที (เช่น 19.32 = 19:32)
    float co2_off_hour = 18.0;   // รองรับชั่วโมง.นาที (เช่น 23.42 = 23:42)
    int co2_on_ppm = 400;
    int co2_off_ppm = 1200;
    unsigned long co2_interval = 3600;  // เปิดทุก 1 ชั่วโมง (วินาที)
    unsigned long co2_duration = 300;   // เปิดครั้งละ 5 นาที (วินาที)
    
    // EC/PH Settings - จะถูกโหลดจาก NVS ใน loadControlSettings()
    bool ec_ph_enabled = false;
    unsigned long ec_ph_time_cycle = 60; // จะถูกโหลดจาก NVS
    float target_ec = 2.2; // จะถูกโหลดจาก NVS
    float kof_ec = 10.0; // จะถูกโหลดจาก NVS
    float target_ph = 6.0; // จะถูกโหลดจาก NVS
    float kof_ph = 1.0; // จะถูกโหลดจาก NVS
    unsigned long agitator_delay = 3600000; // มิลลิวินาที
    unsigned long last_ec_ph_cycle = 0;
    String ph_pump_type = "ACID"; // ประเภทปั๊ม: "ACID" หรือ "BASE"
    
    // Cooling Settings
    bool cooling_enabled = false;
    float cooling_on_temp = 25.0;
    float cooling_off_temp = 22.0;
    
    // Circulation Pump Settings
    bool circulation_enabled = false;
    
    // Water Level Check Settings
    bool water_level_check_enabled = false;
} controlSettings;

// เพิ่มตัวแปรสำหรับการควบคุมแบบ cycle
unsigned long lastControlExecutionTime = 0;
const unsigned long controlExecutionInterval = 1000; // ตรวจสอบการควบคุมทุก 1 วินาที

// เพิ่มตัวแปรสำหรับการส่งสถานะ output ไปยัง MQTT
unsigned long lastOutputStatusTime = 0;
const unsigned long outputStatusInterval = 5000; // ส่งสถานะ output ทุก 5 วินาที (ลดลงเพื่อความเร็ว)

// เพิ่มตัวแปรสำหรับ EC/PH time cycle แยกกัน
unsigned long lastECCycleMillis = 0; // เวลาล่าสุดที่ EC cycle ทำงาน
unsigned long lastPHCycleMillis = 0; // เวลาล่าสุดที่ PH cycle ทำงาน

// ฟังก์ชันสำหรับดำเนินการควบคุมอย่างต่อเนื่อง
void executeControlLogic() {
    if (millis() - lastControlExecutionTime < controlExecutionInterval) {
        return; // ยังไม่ถึงเวลาตรวจสอบ
    }
    
    lastControlExecutionTime = millis();
    
    // ✅ อนุญาตให้ควบคุมอุปกรณ์อื่น แต่ป้องกัน EC/PH เท่านั้น
    if (megaEcPumpRunning || megaPhPumpRunning) {
        Serial.println("🔒 Ultra-Precise pumps active (EC:" + String(megaEcPumpRunning) + ", PH:" + String(megaPhPumpRunning) + ") - Protected mode");
    }
    
    if (unixTimestamp == 0) {
        return; // ยังไม่ได้รับ timestamp
    }
    
    unsigned long currentHour = (unixTimestamp / 3600) % 24;
    unsigned long currenttimeonlyhour = timeOnly;
    String relayCommand = "RELAY:00000000";
    bool needToSendCommand = false;

    // 1. Internal Fan Control (K5 - พัดลมภายในตู้)
    if (controlSettings.internal_fan_enabled) {
        Serial.println("🔍 DEBUG: Internal Fan enabled - fanTimingSent = " + String(fanTimingSent ? "true" : "false"));
        Serial.println("🔍 DEBUG: fanTimingSentTime = " + String(fanTimingSentTime));
        // ใช้ global variable fanTimingSent ที่ประกาศไว้ด้านบน
        
        // ตรวจสอบว่าส่งคำสั่งไปแล้วแต่ไม่ได้รับคำตอบจาก Mega ภายใน 10 วินาที
        if (fanTimingSent && fanTimingSentTime > 0 && (millis() - fanTimingSentTime > 10000)) {
            Serial.println("⚠️ Internal Fan: No response from Mega after 10 seconds, retrying...");
            fanTimingSent = false;
            fanTimingSentTime = 0;
        }
        
        // ส่งคำสั่งทันทีถ้ายังไม่ได้ส่ง (สำหรับ Power Recovery)
        if (!fanTimingSent) {
            String timingCommand = "FAN_TIMING:K5," + String(controlSettings.internal_fan_delay_on) + "," + String(controlSettings.internal_fan_delay_off);
            Serial2.println(timingCommand);
            Serial.println("🌀 Internal Fan: Ultra-Precise Timing sent to Mega2560 (Power Recovery)");
            Serial.println("   Command: " + timingCommand);
            Serial.println("   ⏱️ Delay ON: " + String(controlSettings.internal_fan_delay_on) + "s, Delay OFF: " + String(controlSettings.internal_fan_delay_off) + "s");
            
            // ตั้ง fanTimingSent = true เฉพาะเมื่อส่งคำสั่งสำเร็จ
            // (จะรีเซ็ตเป็น false ถ้าไม่ได้รับคำตอบจาก Mega)
            fanTimingSent = true;
            fanTimingSentTime = millis(); // บันทึกเวลาที่ส่งคำสั่ง
        } else {
            Serial.println("🌀 Internal Fan: Command already sent, waiting for Mega response...");
        }
        
        Serial.println("Internal fan enabled - Status: " + String(fanTimingSent ? "Command Sent" : "Waiting to Send"));
        
        // แปลงเวลาแบบชั่วโมง.นาที เป็นนาทีรวม
        float currentTimeMinutes = (currenttimeonlyhour * 60.0) + ((unixTimestamp % 3600) / 60.0);
        
        // แปลงเวลาแบบชั่วโมง.นาที (เช่น 20.45 = 20:45) เป็นนาทีรวม
        // ใช้วิธีที่แม่นยำกว่าเพื่อหลีกเลี่ยง floating point precision issues
        int onHour = (int)controlSettings.internal_fan_on_hour;
        float onDecimal = controlSettings.internal_fan_on_hour - onHour;
        int onMinute = (int)(onDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float onTimeMinutes = (onHour * 60.0) + onMinute;
        
        int offHour = (int)controlSettings.internal_fan_off_hour;
        float offDecimal = controlSettings.internal_fan_off_hour - offHour;
        int offMinute = (int)(offDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float offTimeMinutes = (offHour * 60.0) + offMinute;
        
        // Debug: แสดงการแปลงเวลา
        Serial.println("🕐 Time Conversion Debug:");
        Serial.println("   ON: " + String(controlSettings.internal_fan_on_hour, 2) + " → " + String(onHour) + "h " + String(onMinute) + "m → " + String(onTimeMinutes, 1) + " min");
        Serial.println("   OFF: " + String(controlSettings.internal_fan_off_hour, 2) + " → " + String(offHour) + "h " + String(offMinute) + "m → " + String(offTimeMinutes, 1) + " min");
        
        // ตรวจสอบช่วงเวลาทำงานในวัน (ใช้นาทีรวม)
        bool timeInRange = false;
        if (onTimeMinutes < offTimeMinutes) {
            timeInRange = (currentTimeMinutes >= onTimeMinutes && currentTimeMinutes <= offTimeMinutes);
        } else {
            timeInRange = (currentTimeMinutes >= onTimeMinutes || currentTimeMinutes <= offTimeMinutes);
        }
        
        Serial.println("🕐 Time Check: Current=" + String(currentTimeMinutes, 1) + "min, ON=" + String(onTimeMinutes, 1) + "min, OFF=" + String(offTimeMinutes, 1) + "min");
        
        if (timeInRange) {
            // ✅ ระบบ Internal Fan Cycle: เปิด/ปิดสลับกันตาม delay_on และ delay_off (แบบเดียวกับ CO2 แต่ไม่มี interval)
            unsigned long currentTime = millis();
            unsigned long delayOnMs = controlSettings.internal_fan_delay_on * 1000;  // แปลงเป็น ms
            unsigned long delayOffMs = controlSettings.internal_fan_delay_off * 1000;  // แปลงเป็น ms
            
            // ✅ ประกาศ static variables นอก if-else เพื่อป้องกันการรีเซ็ตผิดพลาด
            static unsigned long fanCycleStartTime = 0;      // เวลาเริ่มต้น cycle ปัจจุบัน
            static bool fanCycleActive = false;              // สถานะ cycle (true = กำลังทำงาน, false = รอ interval)
            static bool fanOnPeriod = true;                  // สถานะ period (true = ON period, false = OFF period)
            
            // 🔥 FIX: รีเซ็ต Internal Fan cycle state เมื่อได้รับคำสั่งใหม่
            if (controlSettings.internal_fan_enabled && !fanCycleActive) {
                // รีเซ็ต cycle state เพื่อให้คำสั่งใหม่ทำงานทันที
                fanCycleStartTime = 0;
                fanOnPeriod = true; // เริ่มด้วย ON period
                Serial.println("🔄 RESET: Internal Fan cycle state reset for new command");
            }
            
            // Debug: แสดงสถานะปัจจุบัน
            static unsigned long lastDebugTime = 0;
            if (currentTime - lastDebugTime >= 10000) { // ทุก 10 วินาที
                lastDebugTime = currentTime;
                
                Serial.println("🌀 Internal Fan Cycle Debug:");
                Serial.println("   - Delay ON: " + String(controlSettings.internal_fan_delay_on) + "s (" + String(delayOnMs) + "ms)");
                Serial.println("   - Delay OFF: " + String(controlSettings.internal_fan_delay_off) + "s (" + String(delayOffMs) + "ms)");
                Serial.println("   - Current Time: " + String(currentTime) + "ms");
                Serial.println("   - Cycle Active: " + String(fanCycleActive ? "YES" : "NO"));
                Serial.println("   - Fan State: " + String(fan_internal_state ? "ON" : "OFF"));
                Serial.println("   - Period: " + String(fanOnPeriod ? "ON" : "OFF"));
            }
            
            if (!fanCycleActive) {
                // เริ่ม cycle ใหม่ทันที (ครั้งแรกหรือหลังจากรอครบ interval)
                fanCycleActive = true;
                fanCycleStartTime = currentTime;
                fanOnPeriod = true; // เริ่มด้วย ON period
                
                Serial.println("🌀 Internal Fan Cycle Started - ON period for " + String(controlSettings.internal_fan_delay_on) + " seconds");
                
            } else if (fanCycleActive) {
                // กำลังอยู่ใน cycle - ตรวจสอบว่าครบเวลาปัจจุบันหรือยัง
                unsigned long elapsedTime = currentTime - fanCycleStartTime;
                unsigned long currentPeriodMs = fanOnPeriod ? delayOnMs : delayOffMs;
                
                if (elapsedTime < currentPeriodMs) {
                    // ยังอยู่ในช่วง period ปัจจุบัน
                    bool shouldBeOn = fanOnPeriod;
                    if (fan_internal_state != shouldBeOn) {
                        fan_internal_state = shouldBeOn;
                        needToSendCommand = true;
                        String periodStr = fanOnPeriod ? "ON" : "OFF";
                        Serial.println("🌀 Internal Fan " + periodStr + " (K5) - " + periodStr + " period (" + String(elapsedTime/1000) + "s / " + String(currentPeriodMs/1000) + "s)");
                    }
                    if (shouldBeOn) {
                        relayCommand.setCharAt(6 + 4, '1'); // K5 ON
                    }
                } else {
                    // หมด period ปัจจุบันแล้ว - เปลี่ยนเป็น period ถัดไป
                    fanOnPeriod = !fanOnPeriod;
                    fanCycleStartTime = currentTime;
                    
                    String newPeriodStr = fanOnPeriod ? "ON" : "OFF";
                    String newPeriodTime = fanOnPeriod ? String(controlSettings.internal_fan_delay_on) : String(controlSettings.internal_fan_delay_off);
                    Serial.println("🌀 Internal Fan switching to " + newPeriodStr + " period for " + newPeriodTime + " seconds");
                }
            }
            
        } else {
            // นอกช่วงเวลาทำงาน - ปิดพัดลม
            if (fan_internal_state) {
                fan_internal_state = false;
                needToSendCommand = true;
                Serial.println("🌀 Internal fan OFF (K5) - Outside time range (" + String(currentTimeMinutes, 1) + "min)");
            }
        }
    }
    
    // 2. External Fan Control (K3 - พัดลมระบายอากาศ)
    if (controlSettings.external_fan_enabled) {
        Serial.println("🌪️ External Fan Control Enabled");
        Serial.println("   External fan ON when >= " + String(controlSettings.external_fan_on_temp) + "°C, OFF when <= " + String(controlSettings.external_fan_off_temp) + "°C");
        Serial.println("   Current air temperature: " + String(airTemperature) + "°C, Current state: " + String(fan_external_state ? "ON" : "OFF"));
        
        bool shouldBeOn = false;
        if (airTemperature >= controlSettings.external_fan_on_temp) {
            shouldBeOn = true;
            Serial.println("   🌡️ Temperature condition: HIGH (" + String(airTemperature) + " >= " + String(controlSettings.external_fan_on_temp) + ") → should be ON");
        } else if (airTemperature <= controlSettings.external_fan_off_temp) {
            shouldBeOn = false;
            Serial.println("   🌡️ Temperature condition: LOW (" + String(airTemperature) + " <= " + String(controlSettings.external_fan_off_temp) + ") → should be OFF");
        } else {
            shouldBeOn = fan_external_state; // Keep current state (hysteresis)
            Serial.println("   🌡️ Temperature condition: HYSTERESIS (" + String(controlSettings.external_fan_off_temp) + " < " + String(airTemperature) + " < " + String(controlSettings.external_fan_on_temp) + ") → keep current state");
        }
        
        if (shouldBeOn != fan_external_state) {
            fan_external_state = shouldBeOn;
            needToSendCommand = true;
            Serial.println("🌪️ External fan " + String(shouldBeOn ? "ON" : "OFF") + " (K3) - Temp: " + String(airTemperature) + "°C");
        }
        
        if (shouldBeOn) {
            relayCommand.setCharAt(6 + 2, '1'); // K3 - พัดลมระบายอากาศ
        }
    }
    
    // 3. Light Control (K1) - ใช้ hysteresis ตามค่า lux ภายในช่วงเวลา
    if (controlSettings.light_enabled) {
        Serial.println("💡 Light Control Enabled");
        Serial.println("   Light ON: " + String(controlSettings.light_on_hour, 2) + "h, OFF: " + String(controlSettings.light_off_hour, 2) + "h");
        Serial.println("   Light ON when < " + String(controlSettings.light_on_when) + " lux, OFF when > " + String(controlSettings.light_off_when) + " lux");
        Serial.println("   Current hour: " + String(currenttimeonlyhour) + ", Current light: " + String(lightValue) + " lux");

        // แปลงเวลาแบบชั่วโมง.นาที เป็นนาทีรวม
        float currentTimeMinutes = (currenttimeonlyhour * 60.0) + ((unixTimestamp % 3600) / 60.0);
        
        // แปลงเวลาแบบชั่วโมง.นาที (เช่น 20.45 = 20:45) เป็นนาทีรวม
        // ใช้วิธีที่แม่นยำกว่าเพื่อหลีกเลี่ยง floating point precision issues
        int lightOnHour = (int)controlSettings.light_on_hour;
        float lightOnDecimal = controlSettings.light_on_hour - lightOnHour;
        int lightOnMinute = (int)(lightOnDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float lightOnTimeMinutes = (lightOnHour * 60.0) + lightOnMinute;
        
        int lightOffHour = (int)controlSettings.light_off_hour;
        float lightOffDecimal = controlSettings.light_off_hour - lightOffHour;
        int lightOffMinute = (int)(lightOffDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float lightOffTimeMinutes = (lightOffHour * 60.0) + lightOffMinute;
        
        // เงื่อนไขช่วงเวลา (ใช้นาทีรวม)
        bool timeCondition = false;
        if (lightOnTimeMinutes < lightOffTimeMinutes) {
            timeCondition = (currentTimeMinutes >= lightOnTimeMinutes && currentTimeMinutes <= lightOffTimeMinutes);
        } else {
            timeCondition = (currentTimeMinutes >= lightOnTimeMinutes || currentTimeMinutes <= lightOffTimeMinutes);
        }
        
        Serial.println("🕐 Light Time Check: Current=" + String(currentTimeMinutes, 1) + "min, ON=" + String(lightOnTimeMinutes, 1) + "min, OFF=" + String(lightOffTimeMinutes, 1) + "min");

        Serial.println("   Time condition: " + String(timeCondition));

        if (timeCondition) {
            // ใช้ hysteresis: เปิดเมื่อแสงต่ำกว่าเกณฑ์ on_when, ปิดเมื่อสูงกว่า off_when, มิฉะนั้นคงสถานะเดิม
            bool shouldBeOn = light_state;
            if (lightValue < controlSettings.light_on_when) {
                Serial.println("   💡 Light: ON - Ambient light low (" + String(lightValue) + " < " + String(controlSettings.light_on_when) + ")");
                shouldBeOn = true;
            } else if (lightValue > controlSettings.light_off_when) {
                Serial.println("   💡 Light: OFF - Ambient light high (" + String(lightValue) + " > " + String(controlSettings.light_off_when) + ")");
                shouldBeOn = false;
            } else {
                Serial.println("   💡 Light: HOLD - Within hysteresis band, keeping state (" + String(lightValue) + ")");
            }

            if (shouldBeOn != light_state) {
                light_state = shouldBeOn;
                needToSendCommand = true;
                Serial.println(String("💡 Light ") + (light_state ? "ON" : "OFF") + " (K1) - By lux condition");
            }

            if (light_state) {
                relayCommand.setCharAt(6 + 0, '1'); // K1
            }
        } else {
            // นอกช่วงเวลา - ปิดไฟ
            if (light_state) {
                light_state = false;
                needToSendCommand = true;
                Serial.println("💡 Light OFF (K1) - Outside time schedule (" + String(currentTimeMinutes, 1) + "min)");
            }
        }
    }
    
    // 4. CO2 Control (K8) - ระบบ Simple Interval/Duration (เชื่อมโยงกับ Light)
    if (controlSettings.co2_enabled) {
        Serial.println("🌱 CO2 Control Enabled (Light-Linked Simple Timing)");
        Serial.println("   CO2 ON when <= " + String(controlSettings.co2_on_ppm) + " ppm");
        Serial.println("   CO2 Interval: " + String(controlSettings.co2_interval) + "s (เปิด CO2 ทุกๆ " + String(controlSettings.co2_interval) + " วินาที)");
        Serial.println("   CO2 Duration: " + String(controlSettings.co2_duration) + "s (เปิดครั้งละ " + String(controlSettings.co2_duration) + " วินาที)");
        Serial.println("   Current CO2: " + String(co2Value) + " ppm");
        Serial.println("   Light State: " + String(light_state ? "ON" : "OFF") + ", External fan: " + String(fan_external_state ? "ON" : "OFF"));
        
        // ✅ เงื่อนไขหลัก: CO2 ทำงานได้เฉพาะเมื่อ Light เปิด และ External Fan ปิด และ CO2 ต่ำ
        bool canRunCO2 = light_state && !fan_external_state && (co2Value <= controlSettings.co2_on_ppm);
        
        Serial.println("   🔍 CO2 Conditions Check:");
        Serial.println("      Light ON: " + String(light_state ? "✅" : "❌"));
        Serial.println("      External Fan OFF: " + String(!fan_external_state ? "✅" : "❌"));
        Serial.println("      CO2 Low (<= " + String(controlSettings.co2_on_ppm) + "): " + String((co2Value <= controlSettings.co2_on_ppm) ? "✅" : "❌"));
        Serial.println("      Can Run CO2: " + String(canRunCO2 ? "✅ YES" : "❌ NO"));
        
        // ✅ ประกาศ static variables นอก if-else เพื่อป้องกันการรีเซ็ตผิดพลาด
        static unsigned long co2CycleStartTime = 0;      // เวลาเริ่มต้น cycle ปัจจุบัน
        static bool co2CycleActive = false;              // สถานะ cycle (true = กำลังทำงาน, false = รอ interval)
        static bool waitingForNextCycle = false;         // สถานะรอ cycle ถัดไป
        static unsigned long cycleEndTime = 0;           // เวลาที่ cycle จบลง
        
        // 🔥 FIX: รีเซ็ต CO2 cycle state เมื่อได้รับคำสั่งใหม่
        if (controlSettings.co2_enabled && !co2CycleActive && !waitingForNextCycle) {
            // รีเซ็ต cycle state เพื่อให้คำสั่งใหม่ทำงานทันที
            co2CycleStartTime = 0;
            cycleEndTime = 0;
            Serial.println("🔄 RESET: CO2 cycle state reset for new command");
        }
        
        if (canRunCO2) {
            // ✅ ระบบ CO2 Cycle: เริ่มนับ interval หลังจากที่ CO2 เปิดและปิดแล้วเท่านั้น
            unsigned long currentTime = millis();
            unsigned long intervalMs = controlSettings.co2_interval * 1000;  // แปลงเป็น ms
            unsigned long durationMs = controlSettings.co2_duration * 1000;  // แปลงเป็น ms
            
            // Debug: แสดงสถานะปัจจุบัน
            static unsigned long lastDebugTime = 0;
            if (currentTime - lastDebugTime >= 10000) { // ทุก 10 วินาที
                lastDebugTime = currentTime;
                
                Serial.println("🌱 CO2 Cycle Debug:");
                Serial.println("   - Interval: " + String(controlSettings.co2_interval) + "s (" + String(intervalMs) + "ms)");
                Serial.println("   - Duration: " + String(controlSettings.co2_duration) + "s (" + String(durationMs) + "ms)");
                Serial.println("   - Current Time: " + String(currentTime) + "ms");
                Serial.println("   - Cycle Active: " + String(co2CycleActive ? "YES" : "NO"));
                Serial.println("   - Waiting for Next: " + String(waitingForNextCycle ? "YES" : "NO"));
                Serial.println("   - CO2 State: " + String(co2_state ? "ON" : "OFF"));
                
                if (waitingForNextCycle && cycleEndTime > 0) {
                    unsigned long timeWaiting = currentTime - cycleEndTime;
                    unsigned long timeRemaining = (intervalMs > timeWaiting) ? (intervalMs - timeWaiting) : 0;
                    Serial.println("   - Time Since Last Cycle: " + String(timeWaiting/1000) + "s");
                    Serial.println("   - Next Cycle In: " + String(timeRemaining/1000) + "s");
                }
            }
            
            if (!co2CycleActive && !waitingForNextCycle) {
                // เริ่ม cycle ใหม่ทันที (ครั้งแรกหรือหลังจากรอครบ interval)
                co2CycleActive = true;
                co2CycleStartTime = currentTime;
                
                Serial.println("🌱 CO2 Cycle Started - will run for " + String(controlSettings.co2_duration) + " seconds");
                
            } else if (co2CycleActive) {
                // กำลังอยู่ใน cycle - ตรวจสอบว่าครบ duration หรือยัง
                unsigned long elapsedTime = currentTime - co2CycleStartTime;
                
                if (elapsedTime < durationMs) {
                    // ยังอยู่ในช่วง duration - เปิด CO2
                    if (!co2_state) {
                        co2_state = true;
                        needToSendCommand = true;
                        Serial.println("🌱 CO2 ON (K8) - Cycle running (" + String(elapsedTime/1000) + "s / " + String(controlSettings.co2_duration) + "s)");
                    }
                    relayCommand.setCharAt(6 + 7, '1'); // K8 ON
                } else {
                    // หมด duration แล้ว - ปิด CO2 และเริ่มนับ interval
                    co2CycleActive = false;
                    waitingForNextCycle = true;
                    cycleEndTime = currentTime;
                    
                    if (co2_state) {
                        co2_state = false;
                        needToSendCommand = true;
                        Serial.println("🌱 CO2 OFF (K8) - Cycle completed, starting interval countdown (" + String(controlSettings.co2_interval) + "s)");
                    }
                }
                
            } else if (waitingForNextCycle) {
                // รอ interval - ตรวจสอบว่าครบเวลาหรือยัง
                unsigned long timeWaiting = currentTime - cycleEndTime;
                
                if (timeWaiting >= intervalMs) {
                    // ครบ interval แล้ว - เริ่ม cycle ใหม่
                    waitingForNextCycle = false;
                    co2CycleActive = true;
                    co2CycleStartTime = currentTime;
                    
                    Serial.println("🌱 CO2 Interval completed (" + String(timeWaiting/1000) + "s) - Starting new cycle");
                } else {
                    // ยังไม่ครบ interval - ปิด CO2
                    if (co2_state) {
                        co2_state = false;
                        needToSendCommand = true;
                        unsigned long timeRemaining = (intervalMs - timeWaiting) / 1000;
                        Serial.println("🌱 CO2 OFF (K8) - Waiting for next cycle (" + String(timeRemaining) + "s remaining)");
                    }
                }
            }
        } else {
            // ✅ ปิด CO2 เมื่อเงื่อนไขไม่เหมาะสม และรีเซ็ต cycle
            co2CycleActive = false;
            waitingForNextCycle = false;
            cycleEndTime = 0;
            
            if (co2_state) {
                co2_state = false;
                needToSendCommand = true;
                if (!light_state) {
                    Serial.println("🌱 CO2 OFF (K8) - Light is OFF (CO2 requires Light ON)");
                } else if (fan_external_state) {
                    Serial.println("🌱 CO2 OFF (K8) - External fan running (CO2 will be exhausted)");
                } else if (co2Value > controlSettings.co2_on_ppm) {
                    Serial.println("🌱 CO2 OFF (K8) - CO2 level sufficient: " + String(co2Value) + " ppm (> " + String(controlSettings.co2_on_ppm) + ")");
                }
            }
        }
    }
    
    // 5. EC/PH Control (Ultra-Precise Time Cycle) - แยกกันสำหรับ EC และ PH
    if (controlSettings.ec_ph_enabled) {
        
        unsigned long cycleIntervalMs = controlSettings.ec_ph_time_cycle * 1000; // แปลงเป็นมิลลิวินาที
        unsigned long currentTimeMs = millis();
        
        // 🔥 FIX: ตรวจสอบเงื่อนไขเวลาแบบเสถียร
        bool ecTimeCondition = (currentTimeMs - lastECCycleMillis >= cycleIntervalMs);
        bool phTimeCondition = (currentTimeMs - lastPHCycleMillis >= cycleIntervalMs);
        
        // 🔥 FIX: รีเซ็ต lastECCycleMillis และ lastPHCycleMillis เมื่อ force start
        if (forceStartEcPhCycle) {
            lastECCycleMillis = 0; // รีเซ็ตเวลาเพื่อให้เงื่อนไข timeCondition เป็น true
            lastPHCycleMillis = 0; // รีเซ็ตเวลาเพื่อให้เงื่อนไข timeCondition เป็น true
            Serial.println("🔄 RESET: lastECCycleMillis and lastPHCycleMillis reset for immediate start");
        }
        
        // 🔥 FIX: รีเซ็ต force start flag หลังจากใช้แล้ว
        if (forceStartEcPhCycle && (ecTimeCondition || phTimeCondition)) {
            forceStartEcPhCycle = false;
            Serial.println("🔄 FORCE START: Flag reset after triggering cycle start");
        }
        
        // 🔥 FIX: ตรวจสอบว่าควรเริ่ม EC cycle ทันทีหรือไม่
        bool shouldStartECImmediately = false;
        if (forceStartEcPhCycle) {
            shouldStartECImmediately = true;
            Serial.println("⚡ IMMEDIATE START: Force start flag detected - starting EC cycle immediately");
        } else if (ecTimeCondition) {
            shouldStartECImmediately = true;
            Serial.println("⏰ TIME CYCLE: Normal EC time cycle completed - starting new EC cycle");
        }
        
        // 🔥 FIX: ตรวจสอบว่าควรเริ่ม PH cycle ทันทีหรือไม่
        bool shouldStartPHImmediately = false;
        if (forceStartEcPhCycle) {
            shouldStartPHImmediately = true;
            Serial.println("⚡ IMMEDIATE START: Force start flag detected - starting PH cycle immediately");
        } else if (phTimeCondition) {
            shouldStartPHImmediately = true;
            Serial.println("⏰ TIME CYCLE: Normal PH time cycle completed - starting new PH cycle");
        }
        
        // แสดงสถานะการทำงานของระบบ EC/PH ทุก 30 วินาที (ลดความถี่)
        static unsigned long lastECPHStatusTime = 0;
        if (currentTimeMs - lastECPHStatusTime >= 30000) { // ทุก 30 วินาที
            lastECPHStatusTime = currentTimeMs;
            unsigned long timeSinceLastECCycle = currentTimeMs - lastECCycleMillis;
            unsigned long timeSinceLastPHCycle = currentTimeMs - lastPHCycleMillis;
            unsigned long nextECCycleIn = (cycleIntervalMs > timeSinceLastECCycle) ? (cycleIntervalMs - timeSinceLastECCycle) : 0;
            unsigned long nextPHCycleIn = (cycleIntervalMs > timeSinceLastPHCycle) ? (cycleIntervalMs - timeSinceLastPHCycle) : 0;
            
            Serial.println("🧪 EC/PH Status: EC=" + String(megaEcPumpRunning ? "RUN" : "STOP") + 
                          ", PH=" + String(megaPhPumpRunning ? "RUN" : "STOP") + 
                          ", Next EC=" + String(nextECCycleIn/1000) + "s" + 
                          ", Next PH=" + String(nextPHCycleIn/1000) + "s");
        }
        
        // === EC Control Logic ===
        // 🔍 DEBUG: แสดงเฉพาะเมื่อเริ่ม cycle ใหม่
        static unsigned long lastECDebugTime = 0;
        if (shouldStartECImmediately && (currentTimeMs - lastECDebugTime >= 10000)) {
            lastECDebugTime = currentTimeMs;
            Serial.println("🔍 EC Ready: " + String(currentTimeMs - lastECCycleMillis) + "ms/" + String(cycleIntervalMs) + "ms");
        }
        
        // 🔥 FIX: EC ทำงานได้ทันทีเมื่อครบเวลา (ไม่ต้องรอ PH)
        if (!megaEcPumpRunning && shouldStartECImmediately) {
            // 🔥 DEBUG: แสดงค่าที่ใช้จริงในการควบคุม EC
            Serial.println("🔍 DEBUG: EC Control Using Current Settings:");
            Serial.println("   Target EC: " + String(controlSettings.target_ec));
            Serial.println("   Current EC: " + String(ecValue));
            Serial.println("   Kof EC: " + String(controlSettings.kof_ec));
            Serial.println("   Time Cycle: " + String(controlSettings.ec_ph_time_cycle) + "s");
            Serial.println("   EC Enabled: " + String(controlSettings.ec_ph_enabled ? "YES" : "NO"));
            
            // 🔥 แสดงสถานะการเริ่ม cycle (แบบย่อ)
            if (forceStartEcPhCycle) {
                Serial.println("🚀 EC START: Immediate");
            } else {
                Serial.println("⏰ EC START: Time Cycle");
            }
            
            // เปิดปั๊มวัด (K4)
            // relayCommand.setCharAt(6 + 3, '1');
            
            // === ชุดจ่ายปุ๋ย A, B (EC Control) ===
            // E_error = EC - ECที่วัดได้
            float E_error = controlSettings.target_ec - ecValue;
            Serial.println("📊 EC: " + String(controlSettings.target_ec) + "→" + String(ecValue) + " (err=" + String(E_error) + ")");

            if (E_error > 0) {
                // E_error > 0: เป้าหมายสูงกว่าค่าที่วัดได้ → ต้องเติมปุ๋ย
                unsigned long ecPumpDuration = (unsigned long)(E_error * controlSettings.kof_ec * 1000);
                
                // เปิด relay K7 - ชุดจ่ายปุ๋ย A,B
                relayCommand.setCharAt(6 + 6, '1'); // K7 - ชุดจ่ายปุ๋ย A,B
                
                // ส่งคำสั่งจับเวลาไปยัง Mega
                String ecPumpCommand = "PUMP_TIMING:EC," + String(ecPumpDuration);
                Serial2.println(ecPumpCommand);
                Serial.println("🧪 EC Pump: " + String(ecPumpDuration) + "ms");
                needToSendCommand = true;
            } else if (E_error < 0) {
                // E_error < 0: เป้าหมายต่ำกว่าค่าที่วัดได้ → EC สูงเกินไป ต้องปิดปั๊ม
                Serial.println("⚠️ EC Too High: " + String(ecValue) + " > " + String(controlSettings.target_ec));
                Serial.println("🔄 EC Cycle: Sending STOP command to Mega2560");
                
                // ส่งคำสั่งปิดปั๊ม EC ไปยัง Mega
                String ecStopCommand = "PUMP_TIMING:EC,0"; // ระยะเวลา 0 = ปิดทันที
                Serial2.println(ecStopCommand);
                Serial.println("🧪 EC Pump STOP: " + ecStopCommand);
                needToSendCommand = false; // ไม่ต้องส่ง relay command เพิ่ม
            } else {
                // E_error = 0: เป้าหมายเท่ากับค่าที่วัดได้ → ไม่ต้องเติมปุ๋ย
                Serial.println("✅ EC Perfect: " + String(ecValue) + " = " + String(controlSettings.target_ec));
                Serial.println("🔄 EC Cycle: No command sent - cycle continues as scheduled");
                needToSendCommand = false; // 🔥 FIX: ไม่ส่งคำสั่งเมื่อ EC เปอร์เฟค
            }
            
            // ✅ ส่งคำสั่ง relay สำหรับ EC
            if (needToSendCommand) {
                Serial2.println(relayCommand);
                Serial.println("🔄 EC Command: " + relayCommand);
                
                // 🔥 FIX: รีเซ็ตเวลา cycle เฉพาะเมื่อส่งคำสั่งจริงๆ (เริ่ม Time Cycle ใหม่)
                lastECCycleMillis = currentTimeMs;
                Serial.println("⏰ EC Cycle Reset: Next in " + String(controlSettings.ec_ph_time_cycle) + "s");
            } else {
                // 🔥 FIX: ไม่รีเซ็ตเวลา cycle เมื่อไม่ส่งคำสั่ง (EC สูงเกินไปหรือเปอร์เฟค)
                Serial.println("⏰ EC Cycle: No command sent - cycle continues as scheduled");
            }
            
            // 🔥 แจ้งเตือนหาก EC และ PH ทำงานพร้อมกัน
            if (megaPhPumpRunning) {
                Serial.println("⚠️ EC+PH Running Together");
            }
        }
        
        // === PH Control Logic ===
        // 🔥 FIX: PH ทำงานได้ทันทีเมื่อครบเวลา (ไม่ต้องรอ EC)
        if (!megaPhPumpRunning && shouldStartPHImmediately) {
            // 🔥 DEBUG: แสดงค่าที่ใช้จริงในการควบคุม PH
            Serial.println("🔍 DEBUG: PH Control Using Current Settings:");
            Serial.println("   Target PH: " + String(controlSettings.target_ph));
            Serial.println("   Current PH: " + String(waterPH));
            Serial.println("   Kof PH: " + String(controlSettings.kof_ph));
            Serial.println("   PH Pump Type: " + controlSettings.ph_pump_type);
            Serial.println("   Time Cycle: " + String(controlSettings.ec_ph_time_cycle) + "s");
            Serial.println("   PH Enabled: " + String(controlSettings.ec_ph_enabled ? "YES" : "NO"));
            
            // 🔥 แสดงสถานะการเริ่ม cycle (แบบย่อ)
            if (forceStartEcPhCycle) {
                Serial.println("🚀 PH START: Immediate");
            } else {
                Serial.println("⏰ PH START: Time Cycle");
            }
            
            // === ชุดจ่ายกรด/ด่าง (PH Control) - ใช้สูตรใหม่ตามเงื่อนไขที่กำหนด ===
            // ตรวจสอบประเภทปั๊มและใช้สูตรที่เหมาะสม
            Serial.println("📊 PH: " + String(controlSettings.target_ph) + "→" + String(waterPH) + " (" + String(controlSettings.ph_pump_type) + ")");
            
            if (controlSettings.ph_pump_type == "ACID") {
                // กรด: เปิดเมื่อ PH ที่วัดได้สูงกว่าเป้าหมาย
                if (waterPH > controlSettings.target_ph) {
                    // สูตร: เวลาทำงานกรด = |PH ที่วัดได้ - PH เป้าหมาย| × KofPH × 1000
                    unsigned long phPumpDuration = (unsigned long)(abs(waterPH - controlSettings.target_ph) * controlSettings.kof_ph * 1000);
                    
                    // เปิด relay K6 - ชุดจ่ายกรด
                    relayCommand.setCharAt(6 + 5, '1'); // K6 - ชุดจ่ายกรด
                    
                // ส่งคำสั่งจับเวลาไปยัง Mega
                String phPumpCommand = "PUMP_TIMING:PH_ACID," + String(phPumpDuration);
                Serial2.println(phPumpCommand);
                Serial.println("🧪 PH Acid: " + String(phPumpDuration) + "ms");
                } else {
                    // PH ที่วัดได้ต่ำกว่าหรือเท่ากับเป้าหมาย - ส่งคำสั่งปิดปั๊ม
                    Serial.println("✅ PH OK: " + String(waterPH) + " <= " + String(controlSettings.target_ph));
                    Serial.println("🔄 PH Cycle: Sending STOP command to Mega2560");
                    
                    // ส่งคำสั่งปิดปั๊ม PH ไปยัง Mega
                    String phStopCommand = "PUMP_TIMING:PH_ACID,0"; // ระยะเวลา 0 = ปิดทันที
                    Serial2.println(phStopCommand);
                    Serial.println("🧪 PH Acid STOP: " + phStopCommand);
                }
            } else if (controlSettings.ph_pump_type == "BASE") {
                // ด่าง: เปิดเมื่อ PH ที่วัดได้ต่ำกว่าเป้าหมาย
                if (waterPH < controlSettings.target_ph) {
                    // สูตร: เวลาทำงานด่าง = |PH เป้าหมาย - PH ที่วัดได้| × KofPH × 1000
                    unsigned long phPumpDuration = (unsigned long)(abs(controlSettings.target_ph - waterPH) * controlSettings.kof_ph * 1000);
                    
                    // เปิด relay K6 - ชุดจ่ายด่าง
                    relayCommand.setCharAt(6 + 5, '1'); // K6 - ชุดจ่ายด่าง
                    
                    // ส่งคำสั่งจับเวลาไปยัง Mega
                    String phPumpCommand = "PUMP_TIMING:PH_BASE," + String(phPumpDuration);
                    Serial2.println(phPumpCommand);
                    Serial.println("🧪 PH Base: " + String(phPumpDuration) + "ms");
                } else {
                    // PH ที่วัดได้สูงกว่าหรือเท่ากับเป้าหมาย - ส่งคำสั่งปิดปั๊ม
                    Serial.println("✅ PH OK: " + String(waterPH) + " >= " + String(controlSettings.target_ph));
                    Serial.println("🔄 PH Cycle: Sending STOP command to Mega2560");
                    
                    // ส่งคำสั่งปิดปั๊ม PH ไปยัง Mega
                    String phStopCommand = "PUMP_TIMING:PH_BASE,0"; // ระยะเวลา 0 = ปิดทันที
                    Serial2.println(phStopCommand);
                    Serial.println("🧪 PH Base STOP: " + phStopCommand);
                }
            } else {
                Serial.println("⚠️ Unknown PH pump type: " + String(controlSettings.ph_pump_type));
            }
            
            // ✅ ส่งคำสั่ง relay สำหรับ PH
            Serial2.println(relayCommand);
            Serial.println("🔄 PH Command: " + relayCommand);
            
            // 🔥 FIX: ไม่รีเซ็ตเวลา cycle ที่นี่ - จะรีเซ็ตเมื่อ Mega ส่ง "PH_PUMP_STOPPED" กลับมา
            Serial.println("⏰ PH Command Sent - Waiting for Mega to complete pump timing");
            Serial.println("   - Next PH cycle will start after Mega sends 'PH_PUMP_STOPPED'");
            
            // 🔥 แจ้งเตือนหาก EC และ PH ทำงานพร้อมกัน
            if (megaEcPumpRunning) {
                Serial.println("⚠️ EC+PH Running Together");
            }
        }
    }
    
    // 6. Cooling Control
    if (controlSettings.cooling_enabled) {

        bool shouldBeOn = false;
        if (waterTemperature >= controlSettings.cooling_on_temp) {
            // Serial.println("Cooling on");
            shouldBeOn = true;
        } else if (waterTemperature <= controlSettings.cooling_off_temp) {
            // Serial.println("Cooling off");
            shouldBeOn = false;
        } else {
            // Serial.println("Cooling off");
            shouldBeOn = cooling_pump_state; // Keep current state (hysteresis)
        }
        
        if (shouldBeOn != cooling_pump_state) {
            // Serial.println("Cooling state changed");
            cooling_pump_state = shouldBeOn;
            needToSendCommand = true;
            Serial.println("❄️ Cooling " + String(shouldBeOn ? "ON" : "OFF") + " - Water temp: " + String(waterTemperature) + "°C");
        }
        
        if (shouldBeOn) {
            // Serial.println("Cooling should be on");
            relayCommand.setCharAt(6 + 1, '1'); // K2
        }
    }
    
    // 7. Circulation Pump (Always ON when enabled)
    if (controlSettings.circulation_enabled) {
        Serial.println("Circulation pump enabled");
        static unsigned long lastFlowCheck = 0;
        if (millis() - lastFlowCheck >= 10000) { // ตรวจสอบทุก 10 วินาที
            lastFlowCheck = millis();
            
            if (flowRate1 <= 0.1) {
                Serial.println("⚠️ WARNING: Low flow rate! " + String(flowRate1) + " L/min");
                String alertCommand = "FLOW_ALERT:LOW_FLOW," + String(flowRate1);
                Serial2.println(alertCommand);
            }
            
            String pumpCommand = "CIRCULATION_PUMP:ON";
            Serial2.println(pumpCommand);
        }
    }
    
    // 8. Water Level Check
    if (controlSettings.water_level_check_enabled) {
        Serial.println("Water level check enabled");
        static unsigned long lastWaterLevelCheck = 0;
        if (millis() - lastWaterLevelCheck >= 30000) { // ตรวจสอบทุก 30 วินาที
            lastWaterLevelCheck = millis();
            
            if (waterLevel < 20) {
                Serial.println("⚠️ WARNING: Low water level! " + String(waterLevel) + "%");
                String alertCommand = "WATER_ALERT:LOW_LEVEL," + String(waterLevel);
                Serial2.println(alertCommand);
            } else if (waterLevel > 90) {
                Serial.println("⚠️ WARNING: High water level! " + String(waterLevel) + "%");
                String alertCommand = "WATER_ALERT:HIGH_LEVEL," + String(waterLevel);
                Serial2.println(alertCommand);
            }
        }
    }
    
    // ✅ อนุญาตให้ส่งคำสั่ง relay อื่นๆ (Mega จะป้องกัน EC/PH pump เอง)
    if (megaEcPumpRunning || megaPhPumpRunning) {
        Serial.println("🔒 Ultra-Precise pumps protected by Mega (EC:" + String(megaEcPumpRunning) + ", PH:" + String(megaPhPumpRunning) + ")");
    }
    
    // ✅ แก้ไข: ส่งคำสั่ง relay ทันทีเมื่อมีการเปลี่ยนแปลง
    if (needToSendCommand) {
        Serial2.println(relayCommand);
        Serial.println("🔄 Sent continuous control command: " + relayCommand);
        
        // แสดงสถานะ relay พร้อมรายละเอียด External Fan
        Serial.println("Relay states: K1=" + String(relayCommand.charAt(6)) + 
                      " K2=" + String(relayCommand.charAt(7)) +
                      " K3=" + String(relayCommand.charAt(8)) + " (Ext.Fan)" +
                      " K4=" + String(relayCommand.charAt(9)) +
                      " K5=" + String(relayCommand.charAt(10)) + " (Int.Fan)" +
                      " K6=" + String(relayCommand.charAt(11)) + " (PH)" +
                      " K7=" + String(relayCommand.charAt(12)) + " (EC)" +
                      " K8=" + String(relayCommand.charAt(13)) + " (CO2)");
        
        // แสดงข้อมูลเพิ่มเติมสำหรับ External Fan
        if (controlSettings.external_fan_enabled) {
            Serial.println("🌪️ External Fan Debug:");
            Serial.println("   - Command sent: K3=" + String(relayCommand.charAt(8)));
            Serial.println("   - Expected state: " + String(fan_external_state ? "ON" : "OFF"));
            Serial.println("   - Air temp: " + String(airTemperature) + "°C");
            Serial.println("   - ON threshold: >= " + String(controlSettings.external_fan_on_temp) + "°C");
            Serial.println("   - OFF threshold: <= " + String(controlSettings.external_fan_off_temp) + "°C");
        }
    }
    
    // หมายเหตุ: Ultra-Precise Timing ย้ายไปที่ Arduino Mega แล้ว
    // ESP32 ส่งแค่คำสั่ง PUMP_TIMING เพื่อให้ Mega จับเวลาและปิด relay โดยตรง

    // ✅ ส่งคำสั่ง relay ทุก 10 วินาที เพื่อรักษาสถานะปัจจุบัน (ลดลงเพื่อความเร็ว)
    static unsigned long lastRelayCommand = 0;
    if (millis() - lastRelayCommand >= 10000) { // ทุก 10 วินาที
        lastRelayCommand = millis();
        
        // สร้างคำสั่ง relay ตามสถานะปัจจุบัน
        String currentRelayCommand = "RELAY:00000000";
        
        // K1 (Light) - ตำแหน่งที่ 6
        if (light_state) {
            currentRelayCommand.setCharAt(6, '1');
        }
        
        // K2 (Cooling) - ตำแหน่งที่ 7  
        if (cooling_pump_state) {
            currentRelayCommand.setCharAt(7, '1');
        }
        
        // K3 (External Fan) - ตำแหน่งที่ 8
        if (fan_external_state) {
            currentRelayCommand.setCharAt(8, '1');
        }
        
        // K5 (Internal Fan) - ตำแหน่งที่ 10
        if (fan_internal_state) {
            currentRelayCommand.setCharAt(10, '1');
        }
        
        // หมายเหตุ: K6 (PH Pump) และ K7 (EC Pump) จะถูกจัดการโดย Arduino Mega
        // ESP32 ไม่ต้องส่งสถานะของปั๊มเหล่านี้ เพราะ Mega จะปิดอัตโนมัติตามเวลาที่กำหนด
        // *** สำคัญ: ไม่ส่งคำสั่ง K6, K7 ในระหว่างที่ปั๊มกำลังทำงาน ***
        
        // ✅ อนุญาตให้ส่งคำสั่ง relay อื่นๆ (Mega จะป้องกัน K6, K7 เอง)
        if (megaEcPumpRunning || megaPhPumpRunning) {
            Serial.println("🔒 Ultra-Precise pumps active - Mega protecting K6/K7 (EC:" + String(megaEcPumpRunning) + ", PH:" + String(megaPhPumpRunning) + ")");
        }
        
        // K8 (CO2) - ตำแหน่งที่ 13
        if (co2_state) {
            currentRelayCommand.setCharAt(13, '1');
        }
        
        // ส่งคำสั่ง relay ไปยัง Mega2560
        Serial2.println(currentRelayCommand);
        
        // แสดงสถานะ relay ทุกครั้งสำหรับ External Fan debugging
        Serial.println("🔌 Sent relay status command (10s interval): " + currentRelayCommand);
        Serial.println("Relay states: K1=" + String(currentRelayCommand.charAt(6)) + 
                      " K2=" + String(currentRelayCommand.charAt(7)) +
                      " K3=" + String(currentRelayCommand.charAt(8)) + " (Ext.Fan)" +
                      " K4=" + String(currentRelayCommand.charAt(9)) +
                      " K5=" + String(currentRelayCommand.charAt(10)) + " (Int.Fan)" +
                      " K6=" + String(currentRelayCommand.charAt(11)) + " (PH)" +
                      " K7=" + String(currentRelayCommand.charAt(12)) + " (EC)" +
                      " K8=" + String(currentRelayCommand.charAt(13)) + " (CO2)");
        
        // แสดงข้อมูลสถานะ External Fan
        if (controlSettings.external_fan_enabled) {
            Serial.println("🌪️ External Fan Status (10s interval):");
            Serial.println("   - Internal state: " + String(fan_external_state ? "ON" : "OFF"));
            Serial.println("   - Command K3: " + String(currentRelayCommand.charAt(8)));
            Serial.println("   - Air temp: " + String(airTemperature) + "°C");
            Serial.println("   - Settings: ON>=" + String(controlSettings.external_fan_on_temp) + "°C, OFF<=" + String(controlSettings.external_fan_off_temp) + "°C");
        }
    }
}

// ฟังก์ชันสำหรับอัปเดตการตั้งค่าจากคำสั่ง MQTT
void updateControlSettings(JsonDocument& doc) {
    String command = doc["command"].as<String>();
    
    if (command == "Internal_cooling_fan") {
        controlSettings.internal_fan_enabled = true;
        controlSettings.internal_fan_on_hour = doc["value"]["on"].as<float>();
        controlSettings.internal_fan_off_hour = doc["value"]["off"].as<float>();
        controlSettings.internal_fan_delay_on = doc["value"]["delay_on"];
        controlSettings.internal_fan_delay_off = doc["value"]["delay_off"];
        
        // 🔥 ULTRA-PRECISE TIMING: รีเซ็ต Internal Fan cycle state เมื่อได้รับคำสั่งใหม่
        fan_internal_state = false; // รีเซ็ต fan state
        // ใช้ external variable เพื่อรีเซ็ต cycle state
        extern bool internalFanCycleReset;
        internalFanCycleReset = true;
        
        // รีเซ็ต fanTimingSent flag เพื่อให้ส่งคำสั่งใหม่
        fanTimingSent = false;
        fanTimingSentTime = 0;
        
        Serial.println("🔄 RESET: Internal Fan cycle state reset for new command");
        Serial.println("🔍 DEBUG: fanTimingSent = " + String(fanTimingSent ? "true" : "false"));
        Serial.println("🔍 DEBUG: fanTimingSentTime = " + String(fanTimingSentTime));
        Serial.println("   ⏱️ Delay ON: " + String(controlSettings.internal_fan_delay_on) + "s, Delay OFF: " + String(controlSettings.internal_fan_delay_off) + "s");
        
        Serial.println("✅ Updated Internal Fan Settings - ON: " + String(controlSettings.internal_fan_on_hour, 2) + "h, OFF: " + String(controlSettings.internal_fan_off_hour, 2) + "h");
        Serial.println("   📅 Time Format: Hour.Minute (e.g., 19.32 = 19:32)");
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
     if (command == "External_cooling_fan") {
        controlSettings.external_fan_enabled = true;
        controlSettings.external_fan_on_temp = doc["value"]["on_temperature_when"];
        controlSettings.external_fan_off_temp = doc["value"]["off_temperature_when"];
        
        // 🔥 FIX: รีเซ็ต External Fan state flags เมื่อได้รับคำสั่งใหม่
        fan_external_state = false; // รีเซ็ต fan state
        Serial.println("🔄 RESET: External Fan state flags reset for new command");
        
        Serial.println("✅ Updated External Fan Settings:");
        Serial.println("   - Enabled: " + String(controlSettings.external_fan_enabled ? "YES" : "NO"));
        Serial.println("   - ON when >= " + String(controlSettings.external_fan_on_temp) + "°C");
        Serial.println("   - OFF when <= " + String(controlSettings.external_fan_off_temp) + "°C");
        Serial.println("   - Current air temperature: " + String(airTemperature) + "°C");
        Serial.println("   - Current fan state: " + String(fan_external_state ? "ON" : "OFF"));
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
    if (command == "light_control") {
        controlSettings.light_enabled = true;
        controlSettings.light_on_hour = doc["value"]["on"].as<float>();
        controlSettings.light_off_hour = doc["value"]["off"].as<float>();
        controlSettings.light_on_when = doc["value"]["light_on_when"];
        controlSettings.light_off_when = doc["value"]["light_off_when"];
        
        // 🔥 FIX: รีเซ็ต Light state flags เมื่อได้รับคำสั่งใหม่
        light_state = false; // รีเซ็ต light state
        Serial.println("🔄 RESET: Light state flags reset for new command");
        
        Serial.println("✅ Updated Light Settings - ON: " + String(controlSettings.light_on_hour, 2) + "h, OFF: " + String(controlSettings.light_off_hour, 2) + "h");
        Serial.println("   📅 Time Format: Hour.Minute (e.g., 19.32 = 19:32)");
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
    //  if (command == "co2_control") {
    //     controlSettings.co2_enabled = true;
    //     controlSettings.co2_on_hour = doc["value"]["on"];
    //     controlSettings.co2_off_hour = doc["value"]["off"];
    //     controlSettings.co2_on_ppm = doc["value"]["co2_on"];
    //     controlSettings.co2_off_ppm = doc["value"]["co2_off"];
    //     Serial.println("✅ Updated CO2 Settings - ON: " + String(controlSettings.co2_on_hour) + "h, OFF: " + String(controlSettings.co2_off_hour) + "h");
    // }
     if (command == "EC_PH") {
        controlSettings.ec_ph_enabled = true;
        
        // 🔥 FIX: รีเซ็ต state flags เมื่อได้รับคำสั่งใหม่
        ecphCycleActive = false; // รีเซ็ต cycle state
        forceStartEcPhCycle = false; // รีเซ็ต force start flag
        phPumpRunning = false; // รีเซ็ต PH pump state
        Serial.println("🔄 RESET: EC/PH state flags reset for new command");
        
        // 🔥 เมื่อได้รับ time_cycle ใหม่ ให้เริ่ม cycle ทันที!
        bool forceStartCycle = false;
        if (doc["value"].containsKey("time_cycle")) {
            unsigned long newTimeCycle = doc["value"]["time_cycle"];
            if (newTimeCycle != controlSettings.ec_ph_time_cycle) {
                controlSettings.ec_ph_time_cycle = newTimeCycle;
                forceStartCycle = true;
                Serial.println("🚀 NEW Time Cycle detected: " + String(newTimeCycle) + " seconds - FORCING IMMEDIATE START!");
            }
        }
        
        controlSettings.target_ec = doc["value"]["EC"];
        controlSettings.kof_ec = doc["value"]["KofEC"];
        controlSettings.target_ph = doc["value"]["PH"];
        controlSettings.kof_ph = doc["value"]["KofPH"];
        controlSettings.agitator_delay = doc["value"]["AgitatorPump_delay"];
        
        // 🔥 DEBUG: แสดงค่าที่ได้รับจาก MQTT
        Serial.println("🔍 DEBUG: MQTT Received Values:");
        Serial.println("   Time Cycle: " + String(controlSettings.ec_ph_time_cycle) + "s");
        Serial.println("   Target EC: " + String(controlSettings.target_ec));
        Serial.println("   Target PH: " + String(controlSettings.target_ph));
        Serial.println("   Kof EC: " + String(controlSettings.kof_ec));
        Serial.println("   Kof PH: " + String(controlSettings.kof_ph));
        Serial.println("   PH Pump Type: " + controlSettings.ph_pump_type);
        
        // อ่านประเภทปั๊ม PH จาก MQTT
        if (doc["value"].containsKey("ph_pump_type")) {
            controlSettings.ph_pump_type = doc["value"]["ph_pump_type"].as<String>();
        }
        
        // 🔥 Force start cycle ทันทีถ้ามี time_cycle ใหม่
        if (forceStartCycle) {
            forceStartEcPhCycle = true;  // ตั้งค่า flag เพื่อ force start
            // 🔥 เริ่ม time cycle ทันทีเมื่อได้รับคำสั่งใหม่
            lastECCycleMillis = millis();
            lastPHCycleMillis = millis();
            Serial.println("⚡ FORCING EC/PH Cycle to start IMMEDIATELY on next executeControlLogic()");
            Serial.println("   - forceStartEcPhCycle = true");
            Serial.println("   - Time cycles started immediately for both EC and PH");
            Serial.println("   - ecphCycleActive = " + String(ecphCycleActive ? "true" : "false"));
            Serial.println("   - ⚡ SPEED TEST: Using 60 seconds cycle for faster testing");
        }
        
        Serial.println("✅ Updated EC/PH Settings - EC: " + String(controlSettings.target_ec) + ", PH: " + String(controlSettings.target_ph));
        Serial.println("   PH Pump Type: " + String(controlSettings.ph_pump_type));
        Serial.println("   Time Cycle: " + String(controlSettings.ec_ph_time_cycle) + " seconds");
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
     if (command == "Cooling") {
        controlSettings.cooling_enabled = true;
        controlSettings.cooling_on_temp = doc["value"]["on_cooling_when"];
        controlSettings.cooling_off_temp = doc["value"]["off_cooling_when"];
        
        // 🔥 FIX: รีเซ็ต Cooling state flags เมื่อได้รับคำสั่งใหม่
        cooling_pump_state = false; // รีเซ็ต cooling state
        Serial.println("🔄 RESET: Cooling state flags reset for new command");
        
        Serial.println("✅ Updated Cooling Settings - ON: " + String(controlSettings.cooling_on_temp) + "°C, OFF: " + String(controlSettings.cooling_off_temp) + "°C");
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
    if (command == "circulation_pump") {
        controlSettings.circulation_enabled = true;
        Serial.println("✅ Enabled Circulation Pump Control");
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
    if (command == "water_level_check") {
        controlSettings.water_level_check_enabled = true;
        Serial.println("✅ Enabled Water Level Monitoring");
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
    if (command == "light_co2") {
        // รวมคำสั่งไฟและ CO2 - CO2 จะทำงานร่วมกับ Light เท่านั้น
        controlSettings.light_enabled = true;
        controlSettings.co2_enabled = true;
        
        // 🔥 FIX: รีเซ็ต CO2 state flags เมื่อได้รับคำสั่งใหม่
        co2_state = false; // รีเซ็ต CO2 state
        Serial.println("🔄 RESET: CO2 state flags reset for new command");
        
        // ✅ Light และ CO2 ใช้ช่วงเวลาเดียวกัน
        controlSettings.light_on_hour = doc["value"]["on"].as<float>();
        controlSettings.light_off_hour = doc["value"]["off"].as<float>();
        controlSettings.co2_on_hour = doc["value"]["on"].as<float>();    // ใช้เวลาเดียวกับ Light
        controlSettings.co2_off_hour = doc["value"]["off"].as<float>();  // ใช้เวลาเดียวกับ Light
        
        // ✅ CO2 Threshold - เปิดเมื่อ CO2 ต่ำกว่าค่านี้
        controlSettings.co2_on_ppm = doc["value"]["co2_on"];
        // ไม่ใช้ co2_off_ppm อีกต่อไป เพราะใช้ระบบ interval/duration แทน
        
        // อ่านค่าความสว่างจาก MQTT ถ้ามี
        if (doc["value"].containsKey("light_on_when")) {
            controlSettings.light_on_when = doc["value"]["light_on_when"];
        }
        if (doc["value"].containsKey("light_off_when")) {
            controlSettings.light_off_when = doc["value"]["light_off_when"];
        }
        
        // ✅ CO2 Interval/Duration System - ทำงานเหมือน EC/PH แต่แบบง่าย
        if (doc["value"].containsKey("co2_interval")) {
            controlSettings.co2_interval = doc["value"]["co2_interval"].as<unsigned long>();
        } else {
            controlSettings.co2_interval = 10; // ค่าเริ่มต้น 10 วินาที
        }
        
        if (doc["value"].containsKey("co2_duration")) {
            controlSettings.co2_duration = doc["value"]["co2_duration"].as<unsigned long>();
        } else {
            controlSettings.co2_duration = 3; // ค่าเริ่มต้น 3 วินาที
        }
        
        Serial.println("✅ Updated Light+CO2 Integrated Settings (Nested Timing):");
        Serial.println("   🔗 CO2 เชื่อมโยงกับ Light - ทำงานร่วมกันเท่านั้น");
        Serial.println("   💡 Light Schedule: ON " + String(controlSettings.light_on_hour, 2) + "h, OFF " + String(controlSettings.light_off_hour, 2) + "h");
        Serial.println("   📅 Time Format: Hour.Minute (e.g., 19.32 = 19:32)");
        Serial.println("   💡 Light Condition: ON when < " + String(controlSettings.light_on_when) + " lux, OFF when > " + String(controlSettings.light_off_when) + " lux");
        Serial.println("   🌱 CO2 Threshold: ON when <= " + String(controlSettings.co2_on_ppm) + " ppm");
        Serial.println("   ⏰ CO2 Nested Timing:");
        Serial.println("      📅 Interval=" + String(controlSettings.co2_interval) + "s (รอบใหญ่ - ตรวจสอบทุกๆ " + String(controlSettings.co2_interval) + " วินาที)");
        Serial.println("      🔄 Duration=" + String(controlSettings.co2_duration) + "s (รอบย่อย - เปิด CO2 ทุกๆ " + String(controlSettings.co2_duration) + " วินาที ภายในรอบใหญ่)");
        Serial.println("   📋 CO2 Logic: รอบใหญ่ทุก " + String(controlSettings.co2_interval) + "วิ → ภายในรอบเปิด CO2 ทุก " + String(controlSettings.co2_duration) + "วิ → หยุดรอรอบใหญ่ถัดไป");
        Serial.println("   ⚠️  CO2 Safety: ปิดเมื่อ Light ปิด หรือ External Fan เปิด");
        
        // บันทึกการตั้งค่าลง NVS
        saveControlSettings();
    }
}

// ฟังก์ชันสำหรับควบคุมอุปกรณ์แบบ manual
void controlDevice(int pin, bool state, String deviceName) {
    digitalWrite(pin, state ? HIGH : LOW);
    if (debugEnabled) {
        Serial.println(deviceName + (state ? " ON" : " OFF"));
    }
}

// ฟังก์ชันสำหรับอัพเดตสถานะอุปกรณ์ทั้งหมด
void updateDeviceStates() {
    controlDevice(fan_internal_pin, fan_internal_state, "Internal Fan");
    controlDevice(fan_external_pin, fan_external_state, "External Fan");
    controlDevice(light_pin, light_state, "Light");
    controlDevice(co2_pin, co2_state, "CO2");
    controlDevice(cooling_pump_pin, cooling_pump_state, "Cooling Pump");
}

// ฟังก์ชันสำหรับรีเซ็ตสถานะอุปกรณ์ทั้งหมด
void resetAllDevices() {
    fan_internal_state = false;
    fan_external_state = false;
    light_state = false;
    co2_state = false;
    cooling_pump_state = false;
    updateDeviceStates();
    if (debugEnabled) {
        Serial.println("🔄 All devices reset to OFF state");
    }
}

// ฟังก์ชันสำหรับแสดงข้อความดีบัก (ย้ายมาไว้ก่อน executeControlLogic)
void debugPrint(String message) {
  if (debugEnabled) {
    Serial.println(message);
  }
}

// ฟังก์ชันสำหรับเชื่อมต่อ MQTT
void connectToMQTT() {
    // ลองเชื่อมต่อจนกว่าจะสำเร็จ
    while (!client.connected()) {
        Serial.println("Connecting to MQTT...");
        // สร้าง client ID ที่ไม่ซ้ำกัน
        String clientId = "ESP32S3Client-";
        clientId += String(random(0xffff), HEX);
        
        if (client.connect(clientId.c_str(), mqtt_username, mqtt_password)) {
            Serial.println("✅ Connected to MQTT!");
            
            // Subscribe ไปยัง topics ที่ต้องการ
            sprintf(topic_control, "cabinets/%s/control", cabinetId);
            
            // ตรวจสอบการ subscribe topic control ที่ถูกต้อง
            if (client.subscribe(topic_control)) {
                Serial.println("📡 Subscribed to control topic: " + String(topic_control));
            }
            
            // เพิ่มการ subscribe สำหรับ timesync
            if (client.subscribe("timesync2")) {
                Serial.println("📡 Subscribed to: timesync2");
            }
            
            // Subscribe สำหรับ BeeNeXT (รับข้อมูลกลับจากจอ)
            char beeNeXTDataTopic[64];
            sprintf(beeNeXTDataTopic, "cabinets/%s/data", cabinetId);
            if (client.subscribe(beeNeXTDataTopic)) {
                Serial.println("📺 Subscribed to BeeNeXT data topic: " + String(beeNeXTDataTopic));
            }
            
            // ตั้งค่า flag สำหรับส่งข้อมูล BeeNeXT หลังจากเชื่อมต่อ MQTT สำเร็จ
            if (beeNeXTConnected) {
                Serial.println("📺 BeeNeXT: Ready to send data after MQTT connection");
            }
            
        } else {
            Serial.println("⚠️ Failed to connect to MQTT, rc=" + String(client.state()));
            Serial.println("Retrying in 2 seconds...");
            delay(2000);
        }
    }
}

// ฟังก์ชันสำหรับส่งข้อมูล JSON ไปยัง MQTT (รับค่า float)
void publishSensorData(const char* sensorName, float value) {
    // ลบเงื่อนไขการตรวจสอบค่า 0 ออก
    if (!client.connected() || unixTimestamp == 0) {
        return;
    }
    
    // สร้าง JSON document
    StaticJsonDocument<256> jsonDoc;
    
    // เพิ่มข้อมูลตามรูปแบบที่กำหนด
    jsonDoc["cabinet_id"] = cabinetId;
    jsonDoc["sensor"] = sensorName;
    jsonDoc["value"] = value;
    jsonDoc["timestamp"] = unixTimestamp;
    
    // แปลง JSON เป็น string
    char jsonBuffer[256];
    serializeJson(jsonDoc, jsonBuffer);
    
    // สร้าง topic สำหรับส่งข้อมูล
    char topic[50];
    sprintf(topic, "cabinets/%s/data", cabinetId);
    
    // ส่งข้อมูลไปยัง MQTT server
    client.publish(topic, jsonBuffer);
}

// ฟังก์ชันสำหรับส่งข้อมูล JSON ที่มีค่าเป็น Object
void publishSensorDataObject(const char* sensorName, const JsonObject& valueObj) {
    if (!client.connected() || unixTimestamp == 0) {
        return;
    }
    
    // สร้าง JSON document
    StaticJsonDocument<256> jsonDoc;
    
    // เพิ่มข้อมูลตามรูปแบบที่กำหนด
    jsonDoc["cabinet_id"] = cabinetId;
    jsonDoc["sensor"] = sensorName;
    jsonDoc["value"] = valueObj;
    jsonDoc["timestamp"] = unixTimestamp;
    
    // แปลง JSON เป็น string
    char jsonBuffer[256];
    serializeJson(jsonDoc, jsonBuffer);
    
    // สร้าง topic สำหรับส่งข้อมูล
    char topic[50];
    sprintf(topic, "cabinets/%s/data", cabinetId);
    
    // ส่งข้อมูลไปยัง MQTT server
    client.publish(topic, jsonBuffer);
}
// ส่งคำสั่งไปยัง Arduino Mega
void sendJsonCommandToMega(JsonDocument& doc) {
  String output;
  serializeJson(doc, output);
  Serial2.println(output);
}

// ฟังก์ชันแปลงคำสั่ง JSON เป็นคำสั่ง String สำหรับ relay
String convertJsonToRelayCommand(JsonDocument& doc) {
    String command = doc["command"].as<String>();
    
    // สร้างคำสั่ง relay เริ่มต้น (ปิดทุก relay)
    // รูปแบบ: "RELAY:12345678" โดย 1=เปิด, 0=ปิด
    // ตำแหน่ง: // === Relay8 Control (D26-D33) ===
// #define RELAY_IN1    26  // K1 - ชุดหลอดไฟ
// #define RELAY_IN2    27  // K2 - ชุดทำความเย็น
// #define RELAY_IN3    28  // K3 - External Fan Control
// #define RELAY_IN4    29  // K4 - ปั๊มสารละลายขึ้นรางปลูก
// #define RELAY_IN5    30  // K5 - Internal Fan Control 
// #define RELAY_IN6    31  // K6 - ชุดจ่ายกรดไนตริก,ปั๊มกวนสารละลาย
// #define RELAY_IN7    32  // K7 - ชุดจ่ายสารละลาย A,B
// #define RELAY_IN8    33  // K8 - ชุดจ่าย CO2

    String relayCommand = "RELAY:00000000";
    bool commandProcessed = false;
    
    // Internal Fan ถูกจัดการในส่วน Internal_cooling_fan แล้ว
    
    // 1. ควบคุมพัดลมภายในตู้ (Internal Cooling Fan) -> K5 (พัดลมภายในตู้)
    // ตั้งเวลาเริ่ม/หยุด และระยะเวลาเปิด/ปิดสลับกัน
    if (command == "Internal_cooling_fan") {
        commandProcessed = true;
        if (!doc.containsKey("value") || !doc["value"].containsKey("on") || 
            !doc["value"].containsKey("off") || !doc["value"].containsKey("delay_on") || 
            !doc["value"].containsKey("delay_off")) {
            Serial.println("⚠️ Missing required parameters for Internal_cooling_fan");
            return "";
        }
        
        float on = doc["value"]["on"].as<float>();
        float off = doc["value"]["off"].as<float>();
        unsigned long delay_on = doc["value"]["delay_on"];  // เวลาเปิด (วินาที)
        unsigned long delay_off = doc["value"]["delay_off"]; // เวลาปิด (วินาที)
        unsigned long currentHour = (unixTimestamp / 3600) % 24;

        Serial.println("Internal cooling fan control (K5 - พัดลมภายในตู้)");
        Serial.println("ON time: " + String(on, 2) + "h, OFF time: " + String(off, 2) + "h");
        Serial.println("Delay ON: " + String(delay_on) + "s, Delay OFF: " + String(delay_off) + "s");
        Serial.println("Current hour: " + String(currentHour));

        // แปลงเวลาแบบชั่วโมง.นาที เป็นนาทีรวม
        float currentTimeMinutes = (currentHour * 60.0) + ((unixTimestamp % 3600) / 60.0);
        
        // แปลงเวลาแบบชั่วโมง.นาที (เช่น 20.45 = 20:45) เป็นนาทีรวม
        // ใช้วิธีที่แม่นยำกว่าเพื่อหลีกเลี่ยง floating point precision issues
        int onHour = (int)on;
        float onDecimal = on - onHour;
        int onMinute = (int)(onDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float onTimeMinutes = (onHour * 60.0) + onMinute;
        
        int offHour = (int)off;
        float offDecimal = off - offHour;
        int offMinute = (int)(offDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float offTimeMinutes = (offHour * 60.0) + offMinute;
        
        // Debug: แสดงการแปลงเวลา
        Serial.println("🕐 Time Conversion Debug (convertJsonToRelayCommand):");
        Serial.println("   ON: " + String(on, 2) + " → " + String(onHour) + "h " + String(onMinute) + "m → " + String(onTimeMinutes, 1) + " min");
        Serial.println("   OFF: " + String(off, 2) + " → " + String(offHour) + "h " + String(offMinute) + "m → " + String(offTimeMinutes, 1) + " min");
        
        // ตรวจสอบช่วงเวลาทำงาน (ใช้นาทีรวม)
        bool shouldBeOn = false;
        if (onTimeMinutes < offTimeMinutes) {
            shouldBeOn = (currentTimeMinutes >= onTimeMinutes && currentTimeMinutes <= offTimeMinutes);
        } else {
            shouldBeOn = (currentTimeMinutes >= onTimeMinutes || currentTimeMinutes <= offTimeMinutes);
        }
        
        Serial.println("🕐 Time Check: Current=" + String(currentTimeMinutes, 1) + "min, ON=" + String(onTimeMinutes, 1) + "min, OFF=" + String(offTimeMinutes, 1) + "min");
        
        if (shouldBeOn) {
            // ส่งคำสั่ง Ultra-Precise Timing ไป Mega2560
            String timingCommand = "FAN_TIMING:K5," + String(delay_on) + "," + String(delay_off);
            Serial2.println(timingCommand);
            fan_internal_state = true;
            Serial.println("🌀 ULTRA-PRECISE: Internal Fan timing sent to Mega2560");
            Serial.println("   Command: " + timingCommand);
            Serial.println("   Delay ON: " + String(delay_on) + "s, Delay OFF: " + String(delay_off) + "s");
            Serial.println("   🎯 Mega2560 will handle precise timing with ±1ms accuracy");
            
            return timingCommand; // ส่งคำสั่งพิเศษไป Mega แทน relay command
        } else {
            fan_internal_state = false;
            Serial.println("🌀 Internal fan OFF (K5) - Outside time range");
        }
    }
    
    // 2. ควบคุมพัดลมระบายอากาศ (External Cooling Fan) -> K3 (พัดลมระบายอากาศ)
    // ควบคุมด้วยเงื่อนไขอุณหภูมิอากาศ
    if (command == "External_cooling_fan") {
        commandProcessed = true;
        if (!doc.containsKey("value") || !doc["value"].containsKey("on_temperature_when") || 
            !doc["value"].containsKey("off_temperature_when")) {
            Serial.println("⚠️ Missing required parameters for External_cooling_fan");
            return "";
        }
        
        float on_temp = doc["value"]["on_temperature_when"];
        float off_temp = doc["value"]["off_temperature_when"];

        Serial.println("External cooling fan control (K3 - พัดลมระบายอากาศ)");
        Serial.println("ON when temp >= " + String(on_temp) + "°C, OFF when temp <= " + String(off_temp) + "°C");
        Serial.println("Current temperature: " + String(airTemperature) + "°C");

        if (airTemperature >= on_temp) {
            // เปิดพัดลมระบายอากาศ (K3 - ตำแหน่งที่ 2)
            relayCommand.setCharAt(6 + 2, '1');
            fan_external_state = true;
            Serial.println("🌪️ External fan ON (K3) - Temperature control");
        } else if (airTemperature <= off_temp) {
            fan_external_state = false;
            Serial.println("🌪️ External fan OFF (K3)");
        }
    }
    
    // 3. ควบคุมหลอดไฟ (Light) -> K1 (ชุดหลอดไฟ)
    // ควบคุมด้วยการตั้งเวลาเปิด/ปิด และเงื่อนไขความสว่าง
    if (command == "light_control") {
        commandProcessed = true;
        if (!doc.containsKey("value") || !doc["value"].containsKey("on") || 
            !doc["value"].containsKey("off") || !doc["value"].containsKey("light_on_when") || 
            !doc["value"].containsKey("light_off_when")) {
            Serial.println("⚠️ Missing required parameters for light_control");
            return "";
        }
        
        float light_on_hour = doc["value"]["on"].as<float>();
        float light_off_hour = doc["value"]["off"].as<float>();
        unsigned long light_on_when = doc["value"]["light_on_when"];   // ความสว่างน้อยกว่าค่านี้ให้เปิด
        unsigned long light_off_when = doc["value"]["light_off_when"]; // ความสว่างสูงกว่าค่านี้ให้ปิด
        unsigned long currentHour = (unixTimestamp / 3600) % 24;

        Serial.println("Light control (K1 - ชุดหลอดไฟ)");
        Serial.println("Time ON: " + String(light_on_hour, 2) + "h, Time OFF: " + String(light_off_hour, 2) + "h");
        Serial.println("Light ON when < " + String(light_on_when) + " lux, OFF when > " + String(light_off_when) + " lux");
        Serial.println("Current hour: " + String(currentHour) + ", Current light: " + String(lightValue) + " lux");
        
        // แปลงเวลาแบบชั่วโมง.นาที เป็นนาทีรวม
        float currentTimeMinutes = (currentHour * 60.0) + ((unixTimestamp % 3600) / 60.0);
        
        // แปลงเวลาแบบชั่วโมง.นาที (เช่น 20.45 = 20:45) เป็นนาทีรวม
        // ใช้วิธีที่แม่นยำกว่าเพื่อหลีกเลี่ยง floating point precision issues
        int lightOnHour = (int)light_on_hour;
        float lightOnDecimal = light_on_hour - lightOnHour;
        int lightOnMinute = (int)(lightOnDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float lightOnTimeMinutes = (lightOnHour * 60.0) + lightOnMinute;
        
        int lightOffHour = (int)light_off_hour;
        float lightOffDecimal = light_off_hour - lightOffHour;
        int lightOffMinute = (int)(lightOffDecimal * 100 + 0.5); // เพิ่ม 0.5 เพื่อ round
        float lightOffTimeMinutes = (lightOffHour * 60.0) + lightOffMinute;
        
        // ตรวจสอบเงื่อนไขเวลา (ใช้นาทีรวม)
        bool timeCondition = false;
        if (lightOnTimeMinutes < lightOffTimeMinutes) {
            timeCondition = (currentTimeMinutes >= lightOnTimeMinutes && currentTimeMinutes <= lightOffTimeMinutes);
        } else {
            timeCondition = (currentTimeMinutes >= lightOnTimeMinutes || currentTimeMinutes <= lightOffTimeMinutes);
        }
        
        Serial.println("🕐 Light Time Check: Current=" + String(currentTimeMinutes, 1) + "min, ON=" + String(lightOnTimeMinutes, 1) + "min, OFF=" + String(lightOffTimeMinutes, 1) + "min");
        
        // ตรวจสอบเงื่อนไขความสว่าง
        bool lightCondition = (lightValue < light_on_when);
        
        if (timeCondition && lightCondition) {
            // เปิดไฟ (K1 - ตำแหน่งที่ 0)
            relayCommand.setCharAt(6 + 0, '1');
            light_state = true;
            Serial.println("Turn ON light (K1) - Time & Light conditions met");
        } else if (lightValue > light_off_when || !timeCondition) {
            light_state = false;
            Serial.println("Turn OFF light (K1) - Conditions not met");
        }
    }
    
    // 4. ควบคุมเครื่องจ่าย CO2 -> K8 (ชุดจ่าย CO2)
    // ควบคุมด้วยการตั้งเวลาเปิด/ปิด และเงื่อนไขปริมาณ CO2
    // CO2 จะไม่เปิดถ้าพัดลมระบายอากาศเปิดอยู่
    if (command == "co2_control") {
        commandProcessed = true;
        if (!doc.containsKey("value") || !doc["value"].containsKey("on") || 
            !doc["value"].containsKey("off") || !doc["value"].containsKey("co2_on") || 
            !doc["value"].containsKey("co2_off")) {
            Serial.println("⚠️ Missing required parameters for co2_control");
            return "";
        }
        
        int co2_on_hour = doc["value"]["on"];
        int co2_off_hour = doc["value"]["off"];
        int co2_on = doc["value"]["co2_on"];   // CO2 น้อยกว่าค่านี้ให้เปิด
        int co2_off = doc["value"]["co2_off"]; // CO2 สูงกว่าค่านี้ให้ปิด
        unsigned long currentHour = (unixTimestamp / 3600) % 24;

        Serial.println("CO2 control (K8 - ชุดจ่าย CO2)");
        Serial.println("Time ON: " + String(co2_on_hour) + ", Time OFF: " + String(co2_off_hour));
        Serial.println("CO2 ON when < " + String(co2_on) + " ppm, OFF when > " + String(co2_off) + " ppm");
        Serial.println("Current hour: " + String(currentHour) + ", Current CO2: " + String(co2Value) + " ppm");
        Serial.println("External fan state: " + String(fan_external_state ? "ON" : "OFF"));
        
        // ตรวจสอบเงื่อนไขเวลา
        bool timeCondition = false;
        if (co2_on_hour < co2_off_hour) {
            timeCondition = (currentHour >= co2_on_hour && currentHour < co2_off_hour);
        } else {
            timeCondition = (currentHour >= co2_on_hour || currentHour < co2_off_hour);
        }
        
        // ตรวจสอบเงื่อนไข CO2 และพัดลมระบายอากาศ
        bool co2Condition = (co2Value < co2_on);
        bool fanNotRunning = !fan_external_state;
        // bool shouldBeOn = timeCondition && co2Condition && fanNotRunning;
        bool shouldBeOn = co2Condition; 
        
        if (timeCondition && co2Condition && fanNotRunning) {
            // เปิด CO2 (K8 - ตำแหน่งที่ 7)
            relayCommand.setCharAt(6 + 7, '1');
            co2_state = true;
            Serial.println("Turn ON CO2 (K8) - All conditions met");
        } else if (co2Value > co2_off || !timeCondition || !fanNotRunning) {
            co2_state = false;
            if (!fanNotRunning) {
                Serial.println("Turn OFF CO2 (K8) - External fan is running");
            } else {
                Serial.println("Turn OFF CO2 (K8) - Conditions not met");
            }
        }
    }
    
    // 5. ชุดจ่ายปุ๋ย A, B (EC Control) -> K7 (ชุดจ่ายสารละลาย A,B)
    // 6. ชุดจ่ายกรดไนตริก (PH Control) -> K6 (ชุดจ่ายกรดไนตริก)
    // 9. ปั๊มกวนสารละลาย -> K5 (ปั๊มผสมสารละลาย)
    if (command == "EC_PH") {
        commandProcessed = true;
        if (!doc.containsKey("value") || 
            !doc["value"].containsKey("EC") || 
            !doc["value"].containsKey("KofEC") || 
            !doc["value"].containsKey("PH") || 
            !doc["value"].containsKey("KofPH") || 
            !doc["value"].containsKey("AgitatorPump_delay")) {
            Serial.println("⚠️ Missing required parameters for EC_PH");
            return "";
        }
        
        float targetEC = doc["value"]["EC"];
        float kofEC = doc["value"]["KofEC"];
        float targetPH = doc["value"]["PH"];
        float kofPH = doc["value"]["KofPH"];
        unsigned long agitatorDelay = doc["value"]["AgitatorPump_delay"];
        
        // จัดการ time_cycle (ระยะเวลาในแต่ละรอบ)
        static unsigned long lastCycleTime = 0;
        unsigned long time_cycle = 0;
        
        if (doc["value"].containsKey("time_cycle")) {
            time_cycle = doc["value"]["time_cycle"].as<unsigned long>() * 1000; // แปลงเป็น milliseconds
        }
        
        // ตรวจสอบว่าถึงเวลา cycle หรือไม่
        bool shouldRun = true;
        if (time_cycle > 0) {
            if (currentMillis - lastCycleTime >= time_cycle) {
                lastCycleTime = currentMillis;
                shouldRun = true;
            } else {
                shouldRun = false;
            }
        }
        
        if (shouldRun) {
            Serial.println("EC and PH control (K4-ปั๊มวัด, K5-ปั๊มผสม, K6-กรด, K7-EC)");
            Serial.println("Target EC: " + String(targetEC) + ", Current EC: " + String(ecValue));
            Serial.println("Target PH: " + String(targetPH) + ", Current PH: " + String(waterPH));
            Serial.println("Agitator delay: " + String(agitatorDelay) + " ms");

            // คำนวณค่าผิดพลาด
            float ecError = targetEC - ecValue;
            float phError = targetPH - waterPH;

            // เปิดปั๊มวัดค่า EC และ PH (K4 - ตำแหน่งที่ 3)
            relayCommand.setCharAt(6 + 3, '1');
            
            // เปิดปั๊มผสมสารละลาย (K5 - ตำแหน่งที่ 4) - ปั๊มกวนสาร
            relayCommand.setCharAt(6 + 4, '1');
            agitatorPumpRunning = true;
            agitatorPumpStartTime = currentMillis;
            agitatorPumpDelay = agitatorDelay;
            
            // ส่งคำสั่งเวลาทำงานของปั๊มกวนสาร
            String pumpTimingCommand = "PUMP_TIMING:AGITATOR," + String(agitatorDelay);
            Serial2.println(pumpTimingCommand);
            Serial.println("Sent agitator pump timing command: " + pumpTimingCommand);

            // 5. ควบคุมปั๊ม EC (K7 - ชุดจ่ายสารละลาย A,B)
            if (ecError > 0) {
                relayCommand.setCharAt(6 + 6, '1');
                ecPumpRunning = true;
                ecPumpStartTime = currentMillis;
                ecPumpDuration = (unsigned long)(ecError * kofEC * 1000);
                Serial.println("EC is low - Turning ON EC pump (K7) for " + String(ecPumpDuration) + " ms");
                
                String ecPumpCommand = "PUMP_TIMING:EC," + String(ecPumpDuration);
                Serial2.println(ecPumpCommand);
                Serial.println("Sent EC pump timing command: " + ecPumpCommand);
            }

            // 6. ควบคุมปั๊ม PH (K6 - ชุดจ่ายกรด/ด่าง) - ใช้สูตรใหม่
            // ตรวจสอบประเภทปั๊มและใช้สูตรที่เหมาะสม
            if (doc["value"].containsKey("ph_pump_type")) {
                String phPumpType = doc["value"]["ph_pump_type"].as<String>();
                
                if (phPumpType == "ACID") {
                    // กรด: เปิดเมื่อ PH ที่วัดได้สูงกว่าเป้าหมาย
                    if (waterPH > targetPH) {
                        // สูตร: เวลาทำงานกรด = |PH ที่วัดได้ - PH เป้าหมาย| × KofPH × 1000
                        phPumpDuration = (unsigned long)(abs(waterPH - targetPH) * kofPH * 1000);
                        relayCommand.setCharAt(6 + 5, '1');
                        phPumpRunning = true;
                        phPumpStartTime = currentMillis;
                        
                        String phPumpCommand = "PUMP_TIMING:PH_ACID," + String(phPumpDuration);
                        Serial2.println(phPumpCommand);
                        Serial.println("🧪 PH > Target → เติมกรด (ACID)");
                        Serial.println("   สูตร: |PH ที่วัดได้ - PH เป้าหมาย| × KofPH × 1000");
                        Serial.println("   คำนวณ: |" + String(waterPH) + " - " + String(targetPH) + "| × " + String(kofPH) + " × 1000");
                        Serial.println("   ผลลัพธ์: " + String(abs(waterPH - targetPH)) + " × " + String(kofPH) + " × 1000 = " + String(phPumpDuration) + " ms");
                        Serial.println("Sent PH Acid pump timing command: " + phPumpCommand);
                    } else {
                        // ปิดเมื่อ PH ที่วัดได้ต่ำกว่าหรือเท่ากับเป้าหมาย
                        phPumpRunning = false;
                        Serial.println("✅ PH Level OK - No acid needed (PH <= Target)");
                    }
                } else if (phPumpType == "BASE") {
                    // ด่าง: เปิดเมื่อ PH ที่วัดได้ต่ำกว่าเป้าหมาย
                    if (waterPH < targetPH) {
                        // สูตร: เวลาทำงานด่าง = |PH เป้าหมาย - PH ที่วัดได้| × KofPH × 1000
                        phPumpDuration = (unsigned long)(abs(targetPH - waterPH) * kofPH * 1000);
                        relayCommand.setCharAt(6 + 5, '1');
                        phPumpRunning = true;
                        phPumpStartTime = currentMillis;
                        
                        String phPumpCommand = "PUMP_TIMING:PH_BASE," + String(phPumpDuration);
                        Serial2.println(phPumpCommand);
                        Serial.println("🧪 PH < Target → เติมด่าง (BASE)");
                        Serial.println("   สูตร: |PH เป้าหมาย - PH ที่วัดได้| × KofPH × 1000");
                        Serial.println("   คำนวณ: |" + String(targetPH) + " - " + String(waterPH) + "| × " + String(kofPH) + " × 1000");
                        Serial.println("   ผลลัพธ์: " + String(abs(targetPH - waterPH)) + " × " + String(kofPH) + " × 1000 = " + String(phPumpDuration) + " ms");
                        Serial.println("Sent PH Base pump timing command: " + String(phPumpDuration));
                    } else {
                        // ปิดเมื่อ PH ที่วัดได้สูงกว่าหรือเท่ากับเป้าหมาย
                        phPumpRunning = false;
                        Serial.println("✅ PH Level OK - No base needed (PH >= Target)");
                    }
                } else {
                    Serial.println("⚠️ Unknown PH pump type: " + String(phPumpType));
                }
            } else {
                // กรณีไม่มี ph_pump_type ใช้ระบบเดิม
                if (waterPH > targetPH) {
                    // PH > Target → เติมกรด → ใช้สูตร: |PH - Target| × KofPH × 1000
                    phPumpDuration = (unsigned long)(abs(waterPH - targetPH) * kofPH * 1000);
                    relayCommand.setCharAt(6 + 5, '1');
                    phPumpRunning = true;
                    phPumpStartTime = currentMillis;
                    
                    String phPumpCommand = "PUMP_TIMING:PH," + String(phPumpDuration);
                    Serial2.println(phPumpCommand);
                    Serial.println("🧪 PH > Target → เติมกรดไนตริก (Legacy)");
                    Serial.println("   สูตร: |PH - Target| × KofPH × 1000");
                    Serial.println("   คำนวณ: |" + String(waterPH) + " - " + String(targetPH) + "| × " + String(kofPH) + " × 1000");
                    Serial.println("   ผลลัพธ์: " + String(abs(waterPH - targetPH)) + " × " + String(kofPH) + " × 1000 = " + String(phPumpDuration) + " ms");
                    Serial.println("Sent PH pump timing command: " + phPumpCommand);
                } else if (waterPH < targetPH) {
                    // PH < Target → เติมด่าง → ใช้สูตร: |Target - PH| × KofPH × 1000
                    phPumpDuration = (unsigned long)(abs(targetPH - waterPH) * kofPH * 1000);
                    relayCommand.setCharAt(6 + 5, '1');
                    phPumpRunning = true;
                    phPumpStartTime = currentMillis;
                    
                    String phPumpCommand = "PUMP_TIMING:PH," + String(phPumpDuration);
                    Serial2.println(phPumpCommand);
                    Serial.println("🧪 PH < Target → เติมด่าง (Legacy)");
                    Serial.println("   สูตร: |Target - PH| × 1000");
                    Serial.println("   คำนวณ: |" + String(targetPH) + " - " + String(waterPH) + "| × " + String(kofPH) + " × 1000");
                    Serial.println("   ผลลัพธ์: " + String(abs(targetPH - waterPH)) + " × " + String(kofPH) + " × 1000 = " + String(phPumpDuration) + " ms");
                    Serial.println("Sent PH pump timing command: " + phPumpCommand);
                }
            }
        } else {
            Serial.println("Skipping EC/PH control - not at cycle time");
        }
    }
    
    // 7. ชุดทำความเย็นสารละลาย (Cooling) -> K2 (ชุดทำความเย็น)
    // ควบคุมด้วยเงื่อนไขอุณหภูมิของสารละลาย
    if (command == "Cooling") {
        commandProcessed = true;
        if (!doc.containsKey("value") || !doc["value"].containsKey("on_cooling_when") || 
            !doc["value"].containsKey("off_cooling_when")) {
            Serial.println("⚠️ Missing required parameters for Cooling");
            return "";
        }
        
        float on_cooling_when = doc["value"]["on_cooling_when"];
        float off_cooling_when = doc["value"]["off_cooling_when"];

        Serial.println("Cooling control (K2 - ชุดทำความเย็น)");
        Serial.println("ON when water temp >= " + String(on_cooling_when) + "°C, OFF when water temp <= " + String(off_cooling_when) + "°C");
        Serial.println("Current water temperature: " + String(waterTemperature) + "°C");

        // ใช้อุณหภูมิของสารละลาย (waterTemperature) แทนอุณหภูมิอากาศ
        if (waterTemperature >= on_cooling_when) {
            relayCommand.setCharAt(6 + 1, '1');
            cooling_pump_state = true;
            Serial.println("Turn ON cooling system (K2) - Water temperature control");
        } else if (waterTemperature <= off_cooling_when) {
            cooling_pump_state = false;
            Serial.println("Turn OFF cooling system (K2)");
        }
    }
    
    // 8. ปั๊มสารละลายขึ้นรางปลูก - ตรวจสอบการไหลของสารละลาย
    if (command == "circulation_pump") {
        commandProcessed = true;
        Serial.println("Circulation pump control - Always ON with flow monitoring");
        
        // ตรวจสอบการไหลของสารละลาย (ใช้ flow sensor)
        if (flowRate1 <= 0.1) { // ถ้าอัตราการไหลต่ำมาก
            Serial.println("⚠️ WARNING: Low flow rate detected! Flow rate: " + String(flowRate1) + " L/min");
            // ส่งการแจ้งเตือน
            String alertCommand = "FLOW_ALERT:LOW_FLOW," + String(flowRate1);
            Serial2.println(alertCommand);
        } else {
            Serial.println("✅ Flow rate normal: " + String(flowRate1) + " L/min");
        }
        
        // ปั๊มเปิดตลอดเวลา (ไม่ใช้ relay แต่ควบคุมแยก)
        String pumpCommand = "CIRCULATION_PUMP:ON";
        Serial2.println(pumpCommand);
        Serial.println("Circulation pump: Always ON");
    }
    
    // ตรวจสอบระดับน้ำ (Water Level Check)
    if (command == "water_level_check") {
        commandProcessed = true;
        Serial.println("Water level monitoring");
        Serial.println("Current water level: " + String(waterLevel) + "%");
        
        if (waterLevel < 20) {
            Serial.println("⚠️ WARNING: Low water level! Level: " + String(waterLevel) + "%");
            // ส่งการแจ้งเตือน
            String alertCommand = "WATER_ALERT:LOW_LEVEL," + String(waterLevel);
            Serial2.println(alertCommand);
        } else if (waterLevel > 90) {
            Serial.println("⚠️ WARNING: High water level! Level: " + String(waterLevel) + "%");
            String alertCommand = "WATER_ALERT:HIGH_LEVEL," + String(waterLevel);
            Serial2.println(alertCommand);
        }
    }
    
    // รวมคำสั่งไฟและ CO2 (ระบบใหม่ - CO2 เชื่อมโยงกับ Light)
    if (command == "light_co2") {
        commandProcessed = true;
        if (!doc.containsKey("value") || !doc["value"].containsKey("on") || 
            !doc["value"].containsKey("off") || !doc["value"].containsKey("co2_on")) {
            Serial.println("⚠️ Missing required parameters for light_co2 (need: on, off, co2_on)");
            return "";
        }
        
        // อัปเดต controlSettings สำหรับ Light และ CO2 แบบเชื่อมโยง
        controlSettings.light_enabled = true;
        controlSettings.co2_enabled = true;
        
        // ✅ Light และ CO2 ใช้ช่วงเวลาเดียวกัน
        controlSettings.light_on_hour = doc["value"]["on"].as<float>();
        controlSettings.light_off_hour = doc["value"]["off"].as<float>();
        controlSettings.co2_on_hour = doc["value"]["on"].as<float>();    // CO2 ใช้เวลาเดียวกับ Light
        controlSettings.co2_off_hour = doc["value"]["off"].as<float>();  // CO2 ใช้เวลาเดียวกับ Light
        
        // CO2 Threshold
        controlSettings.co2_on_ppm = doc["value"]["co2_on"];
        
        // อ่านค่าความสว่างจาก MQTT ถ้ามี
        if (doc["value"].containsKey("light_on_when")) {
            controlSettings.light_on_when = doc["value"]["light_on_when"];
        }
        if (doc["value"].containsKey("light_off_when")) {
            controlSettings.light_off_when = doc["value"]["light_off_when"];
        }
        
        // ✅ CO2 Interval/Duration System
        if (doc["value"].containsKey("co2_interval")) {
            controlSettings.co2_interval = doc["value"]["co2_interval"].as<unsigned long>();
        } else {
            controlSettings.co2_interval = 10; // ค่าเริ่มต้น 10 วินาที
        }
        
        if (doc["value"].containsKey("co2_duration")) {
            controlSettings.co2_duration = doc["value"]["co2_duration"].as<unsigned long>();
        } else {
            controlSettings.co2_duration = 3; // ค่าเริ่มต้น 3 วินาที
        }
        
        Serial.println("✅ Updated Light+CO2 Integrated Control:");
        Serial.println("   🔗 CO2 linked to Light schedule (same time range)");
        Serial.println("   💡 Light: " + String(controlSettings.light_on_hour, 2) + "h-" + String(controlSettings.light_off_hour, 2) + "h");
        Serial.println("   📅 Time Format: Hour.Minute (e.g., 19.32 = 19:32)");
        Serial.println("   🌱 CO2: ON when <= " + String(controlSettings.co2_on_ppm) + " ppm");
        Serial.println("   ⏰ CO2 Cycle: " + String(controlSettings.co2_interval) + "s interval, " + String(controlSettings.co2_duration) + "s duration");
        Serial.println("   ⚠️  Safety: CO2 OFF when Light OFF or External Fan ON");
        
        // ระบบจะทำงานต่อเนื่องผ่าน executeControlLogic() ตาม controlSettings ที่อัปเดตแล้ว
        Serial.println("🔄 Integrated Light+CO2 control enabled. System will execute continuously.");
    }
    
    // ตรวจสอบว่าคำสั่งถูกประมวลผลหรือไม่
    if (!commandProcessed) {
        Serial.println("⚠️ Unknown command: " + command);
        return "";
    }
    
    return relayCommand;
}

// ฟังก์ชันอัปเดตข้อมูล BeeNeXT (เก็บข้อมูลไว้ใน struct) - แบบ optimized
void updateBeeNeXTData() {
    // ตรวจสอบการเปลี่ยนแปลงข้อมูลก่อนอัปเดต
    bool dataChanged = false;
    
    if (beeNeXTData.co2 != co2Value) {
        beeNeXTData.co2 = co2Value;
        dataChanged = true;
    }
    if (beeNeXTData.light != lightValue) {
        beeNeXTData.light = lightValue;
        dataChanged = true;
    }
    if (abs(beeNeXTData.ec - ecValue) > 0.01) {
        beeNeXTData.ec = ecValue;
        dataChanged = true;
    }
    if (beeNeXTData.waterLevel != waterLevel) {
        beeNeXTData.waterLevel = waterLevel;
        dataChanged = true;
    }
    if (abs(beeNeXTData.airTemp - airTemperature) > 0.1) {
        beeNeXTData.airTemp = airTemperature;
        dataChanged = true;
    }
    if (abs(beeNeXTData.airHumidity - airHumidity) > 0.1) {
        beeNeXTData.airHumidity = airHumidity;
        dataChanged = true;
    }
    if (abs(beeNeXTData.waterTemp - waterTemperature) > 0.1) {
        beeNeXTData.waterTemp = waterTemperature;
        dataChanged = true;
    }
    if (abs(beeNeXTData.ph - waterPH) > 0.01) {
        beeNeXTData.ph = waterPH;
        dataChanged = true;
    }
    if (abs(beeNeXTData.voltage - voltage) > 0.1) {
        beeNeXTData.voltage = voltage;
        dataChanged = true;
    }
    if (abs(beeNeXTData.current - current) > 0.01) {
        beeNeXTData.current = current;
        dataChanged = true;
    }
    if (abs(beeNeXTData.power - power) > 0.1) {
        beeNeXTData.power = power;
        dataChanged = true;
    }
    if (abs(beeNeXTData.flow1 - flowRate1) > 0.01) {
        beeNeXTData.flow1 = flowRate1;
        dataChanged = true;
    }
    if (abs(beeNeXTData.flow2 - flowRate2) > 0.01) {
        beeNeXTData.flow2 = flowRate2;
        dataChanged = true;
    }
    if (abs(beeNeXTData.flow3 - flowRate3) > 0.01) {
        beeNeXTData.flow3 = flowRate3;
        dataChanged = true;
    }
    
    // ตั้งค่า flag เมื่อมีการเปลี่ยนแปลง
    if (dataChanged) {
        beeNeXTDataChanged = true;
        beeNeXTData.hasNewData = true;
    }
}

// ฟังก์ชันส่งข้อมูลไปยัง BeeNeXT แบบ optimized (ส่งเฉพาะข้อมูลที่เปลี่ยนแปลง)
void sendToBeeNeXTOptimized() {
    if (!beeNeXTConnected || unixTimestamp == 0) {
        return;
    }
    
    // ส่งเฉพาะข้อมูลที่เปลี่ยนแปลงจริงๆ
    if (beeNeXTData.co2 != lastBeeNeXTData.co2) {
        LCD.publish("/myBeeNeXT/CO2", String(beeNeXTData.co2));
    }
    if (beeNeXTData.light != lastBeeNeXTData.light) {
        LCD.publish("/myBeeNeXT/LIGHT", String(beeNeXTData.light));
    }
    if (abs(beeNeXTData.ec - lastBeeNeXTData.ec) > 0.01) {
        LCD.publish("/myBeeNeXT/EC", String(beeNeXTData.ec, 2));
    }
    if (beeNeXTData.waterLevel != lastBeeNeXTData.waterLevel) {
        LCD.publish("/myBeeNeXT/WATER_LEVEL", String(beeNeXTData.waterLevel));
    }
    if (abs(beeNeXTData.airTemp - lastBeeNeXTData.airTemp) > 0.1) {
        LCD.publish("/myBeeNeXT/AIR_TEMP", String(beeNeXTData.airTemp, 1));
    }
    if (abs(beeNeXTData.airHumidity - lastBeeNeXTData.airHumidity) > 0.1) {
        LCD.publish("/myBeeNeXT/AIR_HUMIDITY", String(beeNeXTData.airHumidity, 1));
    }
    if (abs(beeNeXTData.waterTemp - lastBeeNeXTData.waterTemp) > 0.1) {
        LCD.publish("/myBeeNeXT/WATER_TEMP", String(beeNeXTData.waterTemp, 1));
    }
    if (abs(beeNeXTData.ph - lastBeeNeXTData.ph) > 0.01) {
        LCD.publish("/myBeeNeXT/PH", String(beeNeXTData.ph, 2));
    }
    if (abs(beeNeXTData.voltage - lastBeeNeXTData.voltage) > 0.1) {
        LCD.publish("/myBeeNeXT/VOLTAGE", String(beeNeXTData.voltage, 1));
    }
    if (abs(beeNeXTData.current - lastBeeNeXTData.current) > 0.01) {
        LCD.publish("/myBeeNeXT/CURRENT", String(beeNeXTData.current, 2));
    }
    if (abs(beeNeXTData.power - lastBeeNeXTData.power) > 0.1) {
        LCD.publish("/myBeeNeXT/POWER", String(beeNeXTData.power, 1));
    }
    if (abs(beeNeXTData.flow1 - lastBeeNeXTData.flow1) > 0.01) {
        LCD.publish("/myBeeNeXT/FLOW1", String(beeNeXTData.flow1, 2));
    }
    if (abs(beeNeXTData.flow2 - lastBeeNeXTData.flow2) > 0.01) {
        LCD.publish("/myBeeNeXT/FLOW2", String(beeNeXTData.flow2, 2));
    }
    if (abs(beeNeXTData.flow3 - lastBeeNeXTData.flow3) > 0.01) {
        LCD.publish("/myBeeNeXT/FLOW3", String(beeNeXTData.flow3, 2));
    }
    
    // อัปเดตข้อมูลล่าสุดและรีเซ็ต flag
    lastBeeNeXTData = beeNeXTData;
    beeNeXTDataChanged = false;
}

// ฟังก์ชันส่งข้อมูลไปยัง BeeNeXT แบบ batch (สำรอง - ส่งทั้งหมด)
void sendToBeeNeXTBatch() {
    if (!beeNeXTConnected || unixTimestamp == 0) {
        return;
    }
    
    // ส่งข้อมูลเซ็นเซอร์ทั้งหมดในครั้งเดียว (batch processing)
    LCD.publish("/myBeeNeXT/CO2", String(beeNeXTData.co2));
    LCD.publish("/myBeeNeXT/LIGHT", String(beeNeXTData.light));
    LCD.publish("/myBeeNeXT/EC", String(beeNeXTData.ec, 2));
    LCD.publish("/myBeeNeXT/WATER_LEVEL", String(beeNeXTData.waterLevel));
    LCD.publish("/myBeeNeXT/AIR_TEMP", String(beeNeXTData.airTemp, 1));
    LCD.publish("/myBeeNeXT/AIR_HUMIDITY", String(beeNeXTData.airHumidity, 1));
    LCD.publish("/myBeeNeXT/WATER_TEMP", String(beeNeXTData.waterTemp, 1));
    LCD.publish("/myBeeNeXT/PH", String(beeNeXTData.ph, 2));
    LCD.publish("/myBeeNeXT/VOLTAGE", String(beeNeXTData.voltage, 1));
    LCD.publish("/myBeeNeXT/CURRENT", String(beeNeXTData.current, 2));
    LCD.publish("/myBeeNeXT/POWER", String(beeNeXTData.power, 1));
    LCD.publish("/myBeeNeXT/FLOW1", String(beeNeXTData.flow1, 2));
    LCD.publish("/myBeeNeXT/FLOW2", String(beeNeXTData.flow2, 2));
    LCD.publish("/myBeeNeXT/FLOW3", String(beeNeXTData.flow3, 2));
    
    // อัปเดตข้อมูลล่าสุด
    lastBeeNeXTData = beeNeXTData;
    beeNeXTDataChanged = false;
}

// ฟังก์ชันส่งข้อมูลไปยัง BeeNeXT แบบตรงและเร็ว (สำรอง)
void sendToBeeNeXTDirect() {
    if (!beeNeXTConnected || unixTimestamp == 0) {
        return;
    }
    
    // ส่งข้อมูลเซ็นเซอร์หลักไปยัง BeeNeXT โดยตรง
    LCD.publish("/myBeeNeXT/CO2", String(co2Value));
    LCD.publish("/myBeeNeXT/LIGHT", String(lightValue));
    LCD.publish("/myBeeNeXT/EC", String(ecValue, 2));
    LCD.publish("/myBeeNeXT/WATER_LEVEL", String(waterLevel));
    LCD.publish("/myBeeNeXT/AIR_TEMP", String(airTemperature, 1));
    LCD.publish("/myBeeNeXT/AIR_HUMIDITY", String(airHumidity, 1));
    LCD.publish("/myBeeNeXT/WATER_TEMP", String(waterTemperature, 1));
    LCD.publish("/myBeeNeXT/PH", String(waterPH, 2));
    LCD.publish("/myBeeNeXT/VOLTAGE", String(voltage, 1));
    LCD.publish("/myBeeNeXT/CURRENT", String(current, 2));
    LCD.publish("/myBeeNeXT/POWER", String(power, 1));
    LCD.publish("/myBeeNeXT/FLOW1", String(flowRate1, 2));
    LCD.publish("/myBeeNeXT/FLOW2", String(flowRate2, 2));
    LCD.publish("/myBeeNeXT/FLOW3", String(flowRate3, 2));
}

// ฟังก์ชัน callback สำหรับ BeeNeXT (สำรอง - ใช้สำหรับข้อมูลอื่นๆ)
void beeNeXTCallback(String topic, String message) {
    // ปิดการใช้งาน callback นี้เพื่อความเร็ว
    // ใช้ sendToBeeNeXTDirect() แทน
    return;
}

// ฟังก์ชันสำหรับประมวลผลหลายคำสั่งพร้อมกัน
String processMultipleCommands(JsonDocument& doc) {
    String relayCommand = "RELAY:00000000";
    bool hasAnyCommand = false;
    
    // ตรวจสอบว่าเป็น array ของคำสั่งหรือไม่
    if (doc.containsKey("commands") && doc["commands"].is<JsonArray>()) {
        JsonArray commands = doc["commands"].as<JsonArray>();
        Serial.println("🔄 Processing " + String(commands.size()) + " commands simultaneously");
        
        for (JsonVariant commandVar : commands) {
            if (commandVar.is<JsonObject>()) {
                JsonObject commandObj = commandVar.as<JsonObject>();
                
                // สร้าง temporary document สำหรับแต่ละคำสั่ง
                DynamicJsonDocument tempDoc(2048);
                tempDoc.set(commandObj);
                
                // ประมวลผลคำสั่งแต่ละตัว
                String singleRelayCommand = convertJsonToRelayCommand(tempDoc);
                
                if (singleRelayCommand != "") {
                    hasAnyCommand = true;
                    // รวม relay commands โดยใช้ OR operation
                    for (int i = 0; i < 8; i++) {
                        if (singleRelayCommand.charAt(6 + i) == '1') {
                            relayCommand.setCharAt(6 + i, '1');
                        }
                    }
                }
            }
        }
        
        if (hasAnyCommand) {
            Serial.println("🔗 Combined relay command: " + relayCommand);
            return relayCommand;
        }
    }
    
    return "";
}

void callback(char* topic, byte* payload, unsigned int length) {
    // แปลง payload เป็น String
    String receivedMessage = "";
    for (unsigned int i = 0; i < length; i++) {
        receivedMessage += (char)payload[i];
    }

    // จัดการกรณี timesync
    if (strcmp(topic, "timesync2") == 0) {
        DynamicJsonDocument timeDoc(256);
        DeserializationError error = deserializeJson(timeDoc, payload);
        if (error) {
            return;
        }

        if (timeDoc.containsKey("unixTimestamp")) {
            unixTimestamp = timeDoc["unixTimestamp"].as<unsigned long>();
            Serial.println("⏰ Received timestamp: " + String(unixTimestamp));
        }

        if (timeDoc.containsKey("timeOnly")) {
            String timeOnlyStr = timeDoc["timeOnly"].as<String>();
            // แปลง "16:00:11" ให้เหลือแค่ 16
            int colonIndex = timeOnlyStr.indexOf(':');
            if (colonIndex > 0) {
                String hourStr = timeOnlyStr.substring(0, colonIndex);
                timeOnly = hourStr.toInt();
                Serial.println("⏰ Received time only hour: " + String(timeOnly));
            }
        }
        return;
    }

    // จัดการข้อมูลสำหรับ BeeNeXT Display
    char beeNeXTDataTopic[64];
    sprintf(beeNeXTDataTopic, "cabinets/%s/data", cabinetId);
    if (strcmp(topic, beeNeXTDataTopic) == 0) {
        beeNeXTCallback(String(topic), receivedMessage);
        return;
    }

    // ตรวจสอบว่าเป็น topic control ที่ถูกต้องหรือไม่
    if (strcmp(topic, topic_control) != 0) {
        return;
    }

    Serial.println("✅ Processing control command from correct topic: " + String(topic_control));

    // Parse JSON สำหรับคำสั่งควบคุม
    DeserializationError error = deserializeJson(doc, payload);
    if (error) {
        Serial.println("⚠️ Failed to parse JSON: " + String(error.f_str()));
        return;
    }

    // ตรวจสอบว่าเป็นหลายคำสั่งพร้อมกันหรือไม่
    if (doc.containsKey("commands") && doc["commands"].is<JsonArray>()) {
        Serial.println("🎯 Processing multiple commands simultaneously");
        
        // ประมวลผลหลายคำสั่งพร้อมกัน
        String multiRelayCommand = processMultipleCommands(doc);
        
        if (multiRelayCommand != "") {
            Serial2.println(multiRelayCommand);
            Serial.println("🔁 Sent combined relay command to Arduino Mega: " + multiRelayCommand);
        }
        
        // อัปเดตการตั้งค่าสำหรับทุกคำสั่ง
        JsonArray commands = doc["commands"].as<JsonArray>();
        for (JsonVariant commandVar : commands) {
            if (commandVar.is<JsonObject>()) {
                JsonObject commandObj = commandVar.as<JsonObject>();
                DynamicJsonDocument tempDoc(2048);
                tempDoc.set(commandObj);
                updateControlSettings(tempDoc);
            }
        }
        
        Serial.println("🔄 Multiple control settings updated. System will execute continuously.");
        return;
    }

    // ตรวจสอบว่ามี command หรือไม่ (สำหรับคำสั่งเดี่ยว)
    if (!doc.containsKey("command")) {
        Serial.println("⚠️ JSON ไม่มีคีย์ 'command' หรือ 'commands'");
        return;
    }

    String command = doc["command"].as<String>();
    Serial.println("🎯 Processing command: " + command);

    // กรณีเป็นคำสั่งควบคุม relay โดยตรง
    if (command == "relay_control") {
        Serial.println("🔁 Received relay control command");
        
        // สร้าง String คำสั่งสำหรับ relay แทนที่จะส่ง JSON ตรงไป
        String relayCommand = "RELAY:";
        
        // ตรวจสอบว่ามีข้อมูล relays หรือไม่
        if (doc.containsKey("relays") && doc["relays"].is<JsonArray>()) {
            JsonArray relays = doc["relays"].as<JsonArray>();
            
            for (int i = 0; i < 8 && i < relays.size(); i++) {
                int state = relays[i];
                relayCommand += String(state);
            }
            
            // เติม 0 ให้ครบ 8 ตำแหน่งถ้าข้อมูลไม่ครบ
            while (relayCommand.length() < 14) { // "RELAY:" + 8 digits = 14 chars
                relayCommand += "0";
            }
            
            // ส่งคำสั่ง String ไปยัง Arduino Mega
            Serial2.println(relayCommand);
            Serial.println("🔁 Sent relay command to Arduino Mega: " + relayCommand);
        } else {
            Serial.println("⚠️ relay_control command missing 'relays' array");
        }
        return;
    }

    // อัปเดตการตั้งค่าการควบคุมจากคำสั่ง MQTT (ระบบใหม่) - ลบการเรียก convertJsonToRelayCommand ออก
    updateControlSettings(doc);
    
    // ระบบจะทำงานต่อเนื่องตามการตั้งค่าที่ได้รับจาก MQTT ผ่าน executeControlLogic()
    Serial.println("🔄 Control settings updated. System will execute continuously.");
}
// ฟังก์ชันสำหรับร้องขอข้อมูลจาก Arduino Mega
void requestDataFromMega() {
    // ✅ อนุญาตให้ร้องขอข้อมูลได้ เพราะ Mega จัดการได้เอง
    if (millis() - lastDataRequestTime >= dataRequestInterval && megaConnected) {
        lastDataRequestTime = millis();
        Serial2.println("DATA_REQUEST");
        
        if (megaEcPumpRunning || megaPhPumpRunning) {
            Serial.println("📡 Data request sent (Ultra-Precise mode: EC:" + String(megaEcPumpRunning) + ", PH:" + String(megaPhPumpRunning) + ")");
        }
    }
}

// ฟังก์ชันสำหรับรับข้อมูลจาก Arduino Mega
void receiveDataFromMega() {
    if (Serial2.available() > 0) {
        String inputString = Serial2.readStringUntil('\n');
        inputString.trim(); // ตัดช่องว่างและตัวอักษรขึ้นบรรทัดใหม่ทิ้ง
        
        // ตรวจสอบว่าข้อมูลเป็น JSON หรือไม่
        if (inputString.startsWith("{")) {
            // เพิ่มขนาด JSON Document เป็น 1024 bytes
            StaticJsonDocument<1024> jsonDoc;
            DeserializationError error = deserializeJson(jsonDoc, inputString);
            
            if (error) {
                // ส่งการยืนยันแม้ว่าจะมีข้อผิดพลาด (เพื่อไม่ให้ Mega รอนาน)
                Serial2.println("JSON_ERROR");
                return;
            }
            
            // บันทึกเวลาที่ได้รับข้อมูลล่าสุดและตั้งค่าสถานะการเชื่อมต่อ
            lastMegaComm = millis();
            megaConnected = true;
            
            // ตรวจสอบประเภทข้อความ (ถ้ามี)
            if (jsonDoc.containsKey("msgType") && jsonDoc["msgType"] == "SENSOR_DATA") {
                // บันทึกข้อมูลเซ็นเซอร์ลงในตัวแปร
                if (jsonDoc.containsKey("co2")) {
                    co2Value = jsonDoc["co2"].as<int>();
                }
                
                if (jsonDoc.containsKey("airTemp")) {
                    airTemperature = jsonDoc["airTemp"].as<float>();
                }
                
                if (jsonDoc.containsKey("airHumidity")) {
                    airHumidity = jsonDoc["airHumidity"].as<float>();
                }
                
                if (jsonDoc.containsKey("light")) {
                    lightValue = jsonDoc["light"].as<unsigned long>();
                }
                
                if (jsonDoc.containsKey("ec")) {
                    ecValue = jsonDoc["ec"].as<float>();
                }
                
                if (jsonDoc.containsKey("ph")) {
                    waterPH = jsonDoc["ph"].as<float>();
                }
                
                if (jsonDoc.containsKey("waterTemp")) {
                    waterTemperature = jsonDoc["waterTemp"].as<float>();
                }
                
                if (jsonDoc.containsKey("waterLevel")) {
                    waterLevel = jsonDoc["waterLevel"].as<int>();
                }
                
                // เพิ่มการอ่านข้อมูลเซ็นเซอร์ AC Power
                if (jsonDoc.containsKey("acVoltage")) {
                    voltage = jsonDoc["acVoltage"].as<float>();
                }
                
                if (jsonDoc.containsKey("acCurrent")) {
                    current = jsonDoc["acCurrent"].as<float>();
                }
                
                if (jsonDoc.containsKey("acPower")) {
                    power = jsonDoc["acPower"].as<float>();
                }
                
                if (jsonDoc.containsKey("acEnergy")) {
                    energy = jsonDoc["acEnergy"].as<float>();
                }
                
                if (jsonDoc.containsKey("acFrequency")) {
                    frequency = jsonDoc["acFrequency"].as<float>();
                }
                
                if (jsonDoc.containsKey("acPowerFactor")) {
                    pf = jsonDoc["acPowerFactor"].as<float>();
                }

                //เพิ่มอัตราการไหลของน้ำ
                if (jsonDoc.containsKey("flowSensor1_LPM")) {
                    flowRate1 = jsonDoc["flowSensor1_LPM"].as<float>();
                }
                
                if (jsonDoc.containsKey("flowSensor2_LPM")) {
                    flowRate2 = jsonDoc["flowSensor2_LPM"].as<float>();
                }
                
                if (jsonDoc.containsKey("flowSensor3_LPM")) {
                    flowRate3 = jsonDoc["flowSensor3_LPM"].as<float>();
                }

                if (jsonDoc.containsKey("flowSensor1_Liters")) {
                    totalLiters1 = jsonDoc["flowSensor1_Liters"].as<float>();
                }
                
                if (jsonDoc.containsKey("flowSensor2_Liters")) {
                    totalLiters2 = jsonDoc["flowSensor2_Liters"].as<float>();
                }
                
                if (jsonDoc.containsKey("flowSensor3_Liters")) {
                    totalLiters3 = jsonDoc["flowSensor3_Liters"].as<float>();
                }

                hasNewSensorData = true;  // ทำเครื่องหมายว่ามีข้อมูลใหม่
                
                // ===== POWER RECOVERY SYSTEM =====
                // เรียกใช้ Power Recovery หลังจากได้รับข้อมูลเซ็นเซอร์ครั้งแรก
                static bool powerRecoveryExecuted = false;
                if (!powerRecoveryExecuted) {
                    powerRecoveryExecuted = true;
                    Serial.println("🔄 === POWER RECOVERY SYSTEM ===");
                    Serial.println("📊 Sensor data received - executing Power Recovery...");
                    Serial.println("🔍 DEBUG: Power Recovery - Loading settings from NVS...");
                    loadControlSettings();
                    Serial.println("🔍 DEBUG: Power Recovery - Settings loaded successfully!");
                }
                
                // อัปเดตข้อมูล BeeNeXT ทันทีเมื่อได้รับข้อมูลใหม่
                updateBeeNeXTData();
                
                // ส่งข้อมูลไปยัง BeeNeXT ทันทีเมื่อได้รับข้อมูลใหม่ (เรียลไทม์) - ใช้แบบ optimized
                if (beeNeXTConnected && unixTimestamp != 0) {
                    sendToBeeNeXTOptimized();
                }
                
                // ส่งการยืนยันกลับไปยัง Arduino Mega
                Serial2.println("DATA_RECEIVED");
                
            } else {
                Serial2.println("UNKNOWN_MSG_TYPE");
            }
        } 
        // ตรวจสอบสถานะปั๊ม EC/PH จาก Mega Ultra-Precise Timing
        else if (inputString.startsWith("EC_PUMP_STOPPED:")) {
            megaEcPumpRunning = false;
            Serial.println("✅ Mega EC Pump completed: " + inputString);
            lastMegaComm = millis();
            megaConnected = true;
            
            // 🔥 FIX: ไม่รีเซ็ต Time Cycle ที่นี่ - ให้ Time Cycle ทำงานเป็นรอบๆ ตามเวลาที่กำหนด
            Serial.println("⏰ EC Pump Stopped - Time Cycle continues as scheduled");
            Serial.println("   - Next EC cycle will start in " + String(controlSettings.ec_ph_time_cycle) + " seconds from last cycle start");
            Serial.println("   - Time Cycle is independent of pump completion");
            
            // ตรวจสอบว่าปั๊มทั้งหมดหยุดแล้วหรือไม่ แล้วรีเซ็ต cycle
            if (!megaEcPumpRunning && !megaPhPumpRunning) {
                ecphCycleActive = false; // รีเซ็ต cycle เมื่อปั๊มทั้งหมดหยุด
                Serial.println("🔄 All pumps stopped - EC/PH Cycle reset, waiting for next cycle");
            }
        }
        else if (inputString.startsWith("PH_PUMP_STOPPED:")) {
            megaPhPumpRunning = false;
            Serial.println("✅ Mega PH Pump completed: " + inputString);
            lastMegaComm = millis();
            megaConnected = true;
            
            // 🔥 FIX: รีเซ็ต PH Time Cycle ทันทีเมื่อปั๊มหยุด (จับเวลาใหม่)
            lastPHCycleMillis = millis();
            Serial.println("⏰ PH Time Cycle Started - Pump completed, next cycle in " + String(controlSettings.ec_ph_time_cycle) + " seconds");
            Serial.println("   - ESP32 will count " + String(controlSettings.ec_ph_time_cycle) + " seconds before sending next PH command");
            Serial.println("   - Mega will handle pump timing when command received");
            
            // ตรวจสอบว่าปั๊มทั้งหมดหยุดแล้วหรือไม่ แล้วรีเซ็ต cycle
            if (!megaEcPumpRunning && !megaPhPumpRunning) {
                ecphCycleActive = false; // รีเซ็ต cycle เมื่อปั๊มทั้งหมดหยุด
                Serial.println("🔄 All pumps stopped - EC/PH Cycle reset, waiting for next cycle");
            }
        }
        else if (inputString.startsWith("EC_PUMP_TIMING_OK")) {
            megaEcPumpRunning = true;
            Serial.println("✅ Mega EC Pump timing started");
            lastMegaComm = millis();
            megaConnected = true;
        }
        else if (inputString.startsWith("PH_PUMP_TIMING_OK")) {
            megaPhPumpRunning = true;
            Serial.println("✅ Mega PH Pump timing started");
            lastMegaComm = millis();
            megaConnected = true;
        }
        else if (inputString.startsWith("FAN_TIMING_OK")) {
            Serial.println("✅ Mega Internal Fan timing started");
            Serial.println("   🎯 Internal Fan will now cycle ON/OFF automatically");
            lastMegaComm = millis();
            megaConnected = true;
            // ตั้ง fanTimingSent = true เมื่อได้รับคำตอบจาก Mega
            fanTimingSent = true;
            fanTimingSentTime = 0; // รีเซ็ตเวลา
        }
        else if (inputString.startsWith("RELAY_REJECTED:ULTRA_PRECISE_ACTIVE")) {
            Serial.println("⚠️ Mega rejected relay command - Ultra-Precise pumps active");
            lastMegaComm = millis();
            megaConnected = true;
        }
        else if (inputString.startsWith("RELAY_OK")) {
            Serial.println("✅ Mega accepted relay command");
            lastMegaComm = millis();
            megaConnected = true;
        }
        // === MUTUAL RESET HEARTBEAT ===
        else if (inputString == "HEARTBEAT_MEGA") {
            lastMegaHeartbeat = millis();
            lastMegaComm = millis();
            megaConnected = true;
            return;
        }
        
        // === MUTUAL RESET COMMAND ===
        else if (inputString == "RESET_ESP32") {
            Serial.println("🔄 Received reset command from Mega2560");
            // Software reset
            ESP.restart();
            return;
        }
        
        // ใช้ indexOf แทน == เพื่อตรวจสอบว่าข้อความมี "MEGA_TEST" อยู่หรือไม่
        else if (inputString.indexOf("MEGA_TEST") >= 0) {
            // ตอบกลับการทดสอบการเชื่อมต่อ
            Serial2.println("ESP32_OK");
            lastMegaComm = millis();
            megaConnected = true;
        } else {
            // Debug: แสดงข้อความที่ไม่รู้จัก
            Serial.println("🔍 Unknown message from Mega: '" + inputString + "'");
            Serial2.println("INVALID_FORMAT");
        }
    }
}

// === MUTUAL RESET FUNCTIONS ===

/**
 * ฟังก์ชันรีเซ็ต Mega2560
 */
void resetMega() {
    // Hardware Reset: ส่งสัญญาณ LOW ไปที่ Mega2560 RESET pin
    digitalWrite(MEGA_RESET_PIN, LOW);
    delay(100);
    digitalWrite(MEGA_RESET_PIN, HIGH);
    
    Serial.println("🔄 Mega2560 reset command sent");
}

/**
 * ฟังก์ชันส่ง Heartbeat ไปยัง Mega2560
 */
void sendHeartbeat() {
    if (millis() - lastHeartbeatSent >= HEARTBEAT_INTERVAL) {
        Serial2.println("HEARTBEAT_ESP32");
        lastHeartbeatSent = millis();
    }
}

/**
 * ฟังก์ชันตรวจสอบ Heartbeat จาก Mega2560
 */
void checkMegaHeartbeat() {
    if (millis() - lastMegaHeartbeat >= HEARTBEAT_TIMEOUT) {
        Serial.println("⚠️ Mega2560 timeout - Resetting...");
        resetMega();
        lastMegaHeartbeat = millis(); // รีเซ็ต timer
    }
}

// ฟังก์ชันตรวจสอบสถานะการเชื่อมต่อกับ Arduino Mega
void checkMegaConnection() {
    // ถ้าไม่ได้รับข้อมูลจาก Mega เกิน 30 วินาที ให้ถือว่าขาดการเชื่อมต่อ
    if (millis() - lastMegaComm > 30000) {
        if (megaConnected) {
            megaConnected = false;
        }
        
        // ทดสอบการเชื่อมต่อใหม่ทุก 5 วินาที (แต่ไม่ขณะที่ปั๊ม Ultra-Precise กำลังทำงาน)
        static unsigned long lastTestTime = 0;
        if (millis() - lastTestTime > 5000) {
            lastTestTime = millis();
            // ✅ อนุญาตให้ทดสอบการเชื่อมต่อได้
            Serial2.println("ESP32_TEST");
            
            if (megaEcPumpRunning || megaPhPumpRunning) {
                Serial.println("🔄 ESP32_TEST sent (Ultra-Precise mode active)");
            }
        }
    }
}

// ฟังก์ชันสำหรับส่งข้อมูลเซ็นเซอร์ทั้งหมดผ่าน MQTT (เร็วและเสถียร)
void publishAllSensorData() {
    if (unixTimestamp == 0) {
        return;
    }
    
    if (!client.connected()) {
        return;
    }
    
    // ส่งข้อมูลเซ็นเซอร์หลักโดยไม่มี delay
    publishSensorData("Water_Level", waterLevel);
    publishSensorData("CO2", co2Value);
    publishSensorData("Light", lightValue);
    publishSensorData("EC", ecValue);
  
    // Air Humidity & Temperature
    StaticJsonDocument<256> airDoc;
    JsonObject airData = airDoc.to<JsonObject>();
    airData["humidity"] = airHumidity;
    airData["temperature"] = airTemperature;
    publishSensorDataObject("Air_Humidity_Temperature", airData);
  
    // Water Temp & PH
    StaticJsonDocument<256> waterDoc;
    JsonObject waterData = waterDoc.to<JsonObject>();
    waterData["temperature"] = waterTemperature;
    waterData["ph"] = waterPH;
    publishSensorDataObject("Water_Temp_PH", waterData);
  
    // Power Meter
    StaticJsonDocument<256> powerDoc;
    JsonObject powerData = powerDoc.to<JsonObject>();
    powerData["voltage"] = voltage;
    powerData["current"] = current;
    powerData["power"] = power;
    powerData["energy"] = energy;
    powerData["frequency"] = frequency;
    powerData["pf"] = pf;
    publishSensorDataObject("PowerMeter", powerData);
  
    // Flow Sensors
    publishSensorData("FlowSensor1_LPM", flowRate1);
    publishSensorData("FlowSensor2_LPM", flowRate2);
    publishSensorData("FlowSensor3_LPM", flowRate3);
    publishSensorData("FlowSensor1_Liters", totalLiters1);
    publishSensorData("FlowSensor2_Liters", totalLiters2);
    publishSensorData("FlowSensor3_Liters", totalLiters3);
}

// ฟังก์ชัน printSystemStatus เพื่อแสดงสถานะของระบบเป็นระยะ
void printSystemStatus() {
    // Function removed - not related to control commands
}

// เพิ่มตัวแปรสำหรับ Batch Processing (แบบง่าย)
struct SimpleBatch {
    String commands[20]; // เก็บ JSON string
    int count;
    unsigned long lastBatchTime;
} commandBatch;

// ฟังก์ชันเพิ่มคำสั่งเข้า batch
void addCommandToBatch(String jsonString) {
    if (commandBatch.count < 20) {
        commandBatch.commands[commandBatch.count] = jsonString;
        commandBatch.count++;
        commandBatch.lastBatchTime = millis();
    }
}

// ฟังก์ชันประมวลผล batch commands
void processBatchCommands() {
    // ประมวลผล batch ทุก 2 วินาที หรือเมื่อ batch เต็ม
    if (commandBatch.count > 0 && 
        (millis() - commandBatch.lastBatchTime > 2000 || commandBatch.count >= 20)) {
        
        Serial.println("🔄 Processing batch of " + String(commandBatch.count) + " commands");
        
        // ประมวลผลคำสั่งทั้งหมดใน batch
        for (int i = 0; i < commandBatch.count; i++) {
            DynamicJsonDocument tempDoc(2048);
            DeserializationError error = deserializeJson(tempDoc, commandBatch.commands[i]);
            if (!error) {
                updateControlSettings(tempDoc);
            }
        }
        
        // รีเซ็ต batch
        commandBatch.count = 0;
        commandBatch.lastBatchTime = millis();
        
        Serial.println("✅ Batch processing completed");
    }
}

// ฟังก์ชันสำหรับส่งสถานะ output ไปยัง MQTT
// void publishOutputStatus() {
//     if (!client.connected()) return;
    
//     DynamicJsonDocument doc(2048);
    
//     // สถานะของ relay หลัก
//     doc["light"] = light_state ? "on" : "off";
//     doc["cooling"] = cooling_pump_state ? "on" : "off";
//     doc["external_fan"] = fan_external_state ? "on" : "off";
//     doc["measurement_pump"] = "off"; // ไม่มีในระบบปัจจุบัน
//     doc["internal_fan"] = fan_internal_state ? "on" : "off";
//     doc["ph_pump"] = phPumpRunning ? "on" : "off";
//     doc["ec_pump"] = ecPumpRunning ? "on" : "off";
//     doc["co2"] = co2_state ? "on" : "off";
    
//     // รายละเอียดของปั๊ม PH
//     if (phPumpRunning) {
//         unsigned long elapsed = millis() - phPumpStartTime;
//         unsigned long remaining = (phPumpDuration > elapsed) ? (phPumpDuration - elapsed) : 0;
//         doc["ph_pump_details"]["elapsed"] = elapsed;
//         doc["ph_pump_details"]["remaining"] = remaining;
//         doc["ph_pump_details"]["total_duration"] = phPumpDuration;
//     }
    
//     // รายละเอียดของปั๊ม EC
//     if (ecPumpRunning) {
//         unsigned long elapsed = millis() - ecPumpStartTime;
//         unsigned long remaining = (ecPumpDuration > elapsed) ? (ecPumpDuration - elapsed) : 0;
//         doc["ec_pump_details"]["elapsed"] = elapsed;
//         doc["ec_pump_details"]["remaining"] = remaining;
//         doc["ec_pump_details"]["total_duration"] = ecPumpDuration;
//     }
    
//     doc["timestamp"] = unixTimestamp;
    
//     String jsonString;
//     serializeJson(doc, jsonString);
    
//     // ส่งไปยัง topic เดียวกับ BeeNeXT
//     char outputStatusTopic[64];
//     sprintf(outputStatusTopic, "cabinets/%s/data", cabinetId);
//     client.publish(outputStatusTopic, jsonString.c_str());
//     Serial.println("📤 Published Output Status to " + String(outputStatusTopic) + ": " + jsonString);
// }

// ฟังก์ชันสำหรับส่งสถานะ output แบบง่าย (ON/OFF เท่านั้น)
void publishSimpleOutputStatus() {
    if (!client.connected()) return;
    
    DynamicJsonDocument doc(512);
    
    doc["K1_Fan_Internal"] = fan_internal_state? "on" : "off";
    doc["K2_Fan_Out"] = fan_external_state? "on" : "off";
    doc["K3_Empty"] = "off";
    doc["K4_chiller"] = cooling_pump_state ?"on":"off";
    doc["K5_Co2"] = co2_state ? "on" : "off";
    doc["K6_Pump A,B"] = megaEcPumpRunning ? "on" : "off";
    doc["K7_Light"] = light_state ? "on" : "off";
    // แสดงประเภทปั๊ม PH ตามการตั้งค่า และสถานะจาก Mega
    if (megaPhPumpRunning) {
        String phPumpType = (controlSettings.ph_pump_type == "ACID") ? "ACID" : "BASE";
        doc["K8_Pump_" + phPumpType] = "on";
    } else {
        doc["K8_Pump_ACID"] = "off";
        doc["K8_Pump_BASE"] = "off";
    }
    doc["timestamp"] = unixTimestamp;
    
    String jsonString;
    serializeJson(doc, jsonString);
    
    // ส่งไปยัง topic เดียวกับ BeeNeXT
    char outputSimpleTopic[64];
    sprintf(outputSimpleTopic, "cabinets/%s/data", cabinetId);
    client.publish(outputSimpleTopic, jsonString.c_str());
    if (debugEnabled) {
        Serial.println("📤 Published Simple Output Status to " + String(outputSimpleTopic) + ": " + jsonString);
    }
}

// ฟังก์ชันสำหรับส่งการเปลี่ยนแปลงสถานะของ output
void publishOutputChange(String deviceName, bool newState, String reason) {
    if (!client.connected()) return;
    
    DynamicJsonDocument doc(512);
    
    doc["device"] = deviceName;
    doc["state"] = newState ? "on" : "off";
    doc["reason"] = reason;
    doc["timestamp"] = unixTimestamp;
    
    String jsonString;
    serializeJson(doc, jsonString);
    
    // ส่งไปยัง topic เดียวกับ BeeNeXT
    char outputChangeTopic[64];
    sprintf(outputChangeTopic, "cabinets/%s/data", cabinetId);
    client.publish(outputChangeTopic, jsonString.c_str());
    Serial.println("📤 Published Output Change to " + String(outputChangeTopic) + ": " + jsonString);
}

// ===== POWER RECOVERY SYSTEM FUNCTIONS =====

/**
 * ฟังก์ชันบันทึกการตั้งค่าการควบคุมลง NVS
 * เรียกใช้ทุกครั้งที่มีการอัปเดตการตั้งค่า
 */
void saveControlSettings() {
    Serial.println("💾 Saving control settings to NVS...");
    
    if (!preferences.begin(NVS_NAMESPACE, false)) {
        Serial.println("❌ Failed to open NVS namespace for writing");
        return;
    }
    



    
    // บันทึก Internal Fan Settings
    preferences.putBool("int_fan_enabled", controlSettings.internal_fan_enabled);
    preferences.putFloat("int_fan_on_hour", controlSettings.internal_fan_on_hour);
    preferences.putFloat("int_fan_off", controlSettings.internal_fan_off_hour);
    preferences.putULong("if_delay_on", controlSettings.internal_fan_delay_on);
    preferences.putULong("if_delay_off", controlSettings.internal_fan_delay_off);
    
    // บันทึก External Fan Settings
    preferences.putBool("ext_fan_enabled", controlSettings.external_fan_enabled);
    preferences.putFloat("ext_fan_on_temp", controlSettings.external_fan_on_temp);
    preferences.putFloat("ef_off_temp", controlSettings.external_fan_off_temp);
    
    // บันทึก Light Settings
    preferences.putBool("light_enabled", controlSettings.light_enabled);
    preferences.putFloat("light_on_hour", controlSettings.light_on_hour);
    preferences.putFloat("light_off_hour", controlSettings.light_off_hour);
    preferences.putULong("light_on_when", controlSettings.light_on_when);
    preferences.putULong("light_off_when", controlSettings.light_off_when);
    
    // บันทึก CO2 Settings
    preferences.putBool("co2_enabled", controlSettings.co2_enabled);
    preferences.putFloat("co2_on_hour", controlSettings.co2_on_hour);
    preferences.putFloat("co2_off_hour", controlSettings.co2_off_hour);
    preferences.putInt("co2_on_ppm", controlSettings.co2_on_ppm);
    preferences.putInt("co2_off_ppm", controlSettings.co2_off_ppm);
    preferences.putULong("co2_interval", controlSettings.co2_interval);
    preferences.putULong("co2_duration", controlSettings.co2_duration);
    
    // บันทึก EC/PH Settings
    preferences.putBool("ec_ph_enabled", controlSettings.ec_ph_enabled);
    preferences.putULong("ecph_cycle", controlSettings.ec_ph_time_cycle);
    preferences.putFloat("target_ec", controlSettings.target_ec);
    preferences.putFloat("kof_ec", controlSettings.kof_ec);
    preferences.putFloat("target_ph", controlSettings.target_ph);
    preferences.putFloat("kof_ph", controlSettings.kof_ph);
    preferences.putULong("agitator_delay", controlSettings.agitator_delay);
    preferences.putULong("last_ecph", controlSettings.last_ec_ph_cycle);
    preferences.putString("ph_pump_type", controlSettings.ph_pump_type);
    
    // 🔥 DEBUG: แสดงค่าที่บันทึกลง NVS
    Serial.println("💾 DEBUG: Saving EC/PH Settings to NVS:");
    Serial.println("   EC/PH Enabled: " + String(controlSettings.ec_ph_enabled));
    Serial.println("   Time Cycle: " + String(controlSettings.ec_ph_time_cycle) + "s");
    Serial.println("   Target EC: " + String(controlSettings.target_ec));
    Serial.println("   Target PH: " + String(controlSettings.target_ph));
    Serial.println("   Kof EC: " + String(controlSettings.kof_ec));
    Serial.println("   Kof PH: " + String(controlSettings.kof_ph));
    Serial.println("   PH Pump Type: " + controlSettings.ph_pump_type);
    Serial.println("   Last EC/PH Cycle: " + String(controlSettings.last_ec_ph_cycle));
    
    // บันทึก Cooling Settings
    preferences.putBool("cooling_enabled", controlSettings.cooling_enabled);
    preferences.putFloat("cooling_on_temp", controlSettings.cooling_on_temp);
    preferences.putFloat("cooling_off_temp", controlSettings.cooling_off_temp);
    
    // บันทึก Circulation Pump Settings
    preferences.putBool("circulation_enabled", controlSettings.circulation_enabled);
    
    // บันทึก Water Level Check Settings
    preferences.putBool("water_level_check_enabled", controlSettings.water_level_check_enabled);
    
    // บันทึก Device States (สถานะอุปกรณ์ปัจจุบัน)
    preferences.putBool("fan_internal_state", fan_internal_state);
    preferences.putBool("fan_external_state", fan_external_state);
    preferences.putBool("light_state", light_state);
    preferences.putBool("co2_state", co2_state);
    preferences.putBool("cooling_pump_state", cooling_pump_state);
    
    // บันทึก timestamp สำหรับติดตามการอัปเดตล่าสุด
    preferences.putULong("last_save_time", millis());
    
    preferences.end();
    
    Serial.println("✅ Control settings saved to NVS successfully");
}

/**
 * ฟังก์ชันโหลดการตั้งค่าการควบคุมจาก NVS
 * เรียกใช้ใน setup() เพื่อกู้คืนการตั้งค่าหลังจาก reset หรือไฟดับ
 */
void loadControlSettings() {
    Serial.println("📂 Loading control settings from NVS...");
    
    if (!preferences.begin(NVS_NAMESPACE, true)) {
        Serial.println("❌ Failed to open NVS namespace for reading");
        return;
    }
    
    // ตรวจสอบว่ามีข้อมูลที่บันทึกไว้หรือไม่
    if (!preferences.isKey("last_save_time")) {
        Serial.println("ℹ️ No saved settings found in NVS - using defaults");
        preferences.end();
        return;
    }

    // 🔥 ล้างข้อมูลเก่าใน NVS ที่ใช้ key names เก่า (ถ้ามี)
    // ไม่ต้องลบเพราะ key names ใหม่ใช้แล้ว
    
    Serial.println("🧹 NVS cleanup completed");
    

    
    // โหลด Internal Fan Settings
    controlSettings.internal_fan_enabled = preferences.getBool("int_fan_enabled", false);
    controlSettings.internal_fan_on_hour = preferences.getFloat("int_fan_on_hour", 8.0);
    controlSettings.internal_fan_off_hour = preferences.getFloat("int_fan_off", 20.0);  // ← แก้ให้ตรงกับ save
    controlSettings.internal_fan_delay_on = preferences.getULong("if_delay_on", 1800);
    controlSettings.internal_fan_delay_off = preferences.getULong("if_delay_off", 900);
    
    // โหลด External Fan Settings
    controlSettings.external_fan_enabled = preferences.getBool("ext_fan_enabled", false);
    controlSettings.external_fan_on_temp = preferences.getFloat("ext_fan_on_temp", 28.0);
    controlSettings.external_fan_off_temp = preferences.getFloat("ef_off_temp", 25.0);
    
    // โหลด Light Settings
    controlSettings.light_enabled = preferences.getBool("light_enabled", false);
    controlSettings.light_on_hour = preferences.getFloat("light_on_hour", 12.0);
    controlSettings.light_off_hour = preferences.getFloat("light_off_hour", 13.0);
    controlSettings.light_on_when = preferences.getULong("light_on_when", 5000);
    controlSettings.light_off_when = preferences.getULong("light_off_when", 15000);
    
    // โหลด CO2 Settings
    controlSettings.co2_enabled = preferences.getBool("co2_enabled", false);
    controlSettings.co2_on_hour = preferences.getFloat("co2_on_hour", 6.0);
    controlSettings.co2_off_hour = preferences.getFloat("co2_off_hour", 18.0);
    controlSettings.co2_on_ppm = preferences.getInt("co2_on_ppm", 400);
    controlSettings.co2_off_ppm = preferences.getInt("co2_off_ppm", 1200);
    controlSettings.co2_interval = preferences.getULong("co2_interval", 3600);
    controlSettings.co2_duration = preferences.getULong("co2_duration", 300);
    
    // โหลด EC/PH Settings
    controlSettings.ec_ph_enabled = preferences.getBool("ec_ph_enabled", false);
    controlSettings.ec_ph_time_cycle = preferences.getULong("ecph_cycle", 60); // 🔥 FIX: ใช้ 60 วินาทีแทน 28800
    controlSettings.target_ec = preferences.getFloat("target_ec", 2.2);
    controlSettings.kof_ec = preferences.getFloat("kof_ec", 10.0);
    controlSettings.target_ph = preferences.getFloat("target_ph", 6.0);
    controlSettings.kof_ph = preferences.getFloat("kof_ph", 1.0);
    
    // 🔥 FIX: แสดงค่าที่โหลดจาก NVS
    Serial.println("📂 NVS Loaded Values:");
    Serial.println("   EC/PH Enabled: " + String(controlSettings.ec_ph_enabled));
    Serial.println("   Time Cycle: " + String(controlSettings.ec_ph_time_cycle) + "s");
    Serial.println("   Target EC: " + String(controlSettings.target_ec));
    Serial.println("   Target PH: " + String(controlSettings.target_ph));
    Serial.println("   Kof EC: " + String(controlSettings.kof_ec));
    Serial.println("   Kof PH: " + String(controlSettings.kof_ph));
    Serial.println("   PH Pump Type: " + controlSettings.ph_pump_type);
    Serial.println("   Last EC/PH Cycle: " + String(controlSettings.last_ec_ph_cycle));
    
    // 🔥 DEBUG: แสดงค่าทั้งหมดที่โหลดจาก NVS
    Serial.println("🔍 DEBUG: All Loaded Control Settings:");
    Serial.println("   Internal Fan: " + String(controlSettings.internal_fan_enabled ? "ON" : "OFF"));
    Serial.println("   External Fan: " + String(controlSettings.external_fan_enabled ? "ON" : "OFF"));
    Serial.println("   Light: " + String(controlSettings.light_enabled ? "ON" : "OFF"));
    Serial.println("   CO2: " + String(controlSettings.co2_enabled ? "ON" : "OFF"));
    Serial.println("   Cooling: " + String(controlSettings.cooling_enabled ? "ON" : "OFF"));
    Serial.println("   Circulation: " + String(controlSettings.circulation_enabled ? "ON" : "OFF"));
    Serial.println("   Water Level Check: " + String(controlSettings.water_level_check_enabled ? "ON" : "OFF"));
    controlSettings.agitator_delay = preferences.getULong("agitator_delay", 3600000);
    controlSettings.last_ec_ph_cycle = preferences.getULong("last_ecph", 0);
    controlSettings.ph_pump_type = preferences.getString("ph_pump_type", "ACID");
    
    // โหลด Cooling Settings
    controlSettings.cooling_enabled = preferences.getBool("cooling_enabled", false);
    controlSettings.cooling_on_temp = preferences.getFloat("cooling_on_temp", 25.0);
    controlSettings.cooling_off_temp = preferences.getFloat("cooling_off_temp", 22.0);
    
    // โหลด Circulation Pump Settings
    controlSettings.circulation_enabled = preferences.getBool("circulation_enabled", false);
    
    // โหลด Water Level Check Settings
    controlSettings.water_level_check_enabled = preferences.getBool("water_level_check_enabled", false);
    
    // โหลด Device States (สถานะอุปกรณ์ปัจจุบัน)
    fan_internal_state = preferences.getBool("fan_internal_state", false);
    fan_external_state = preferences.getBool("fan_external_state", false);
    light_state = preferences.getBool("light_state", false);
    co2_state = preferences.getBool("co2_state", false);
    cooling_pump_state = preferences.getBool("cooling_pump_state", false);
    
    unsigned long lastSaveTime = preferences.getULong("last_save_time", 0);
    preferences.end();
    
    Serial.println("✅ Control settings loaded from NVS successfully");
    Serial.println("   Last saved: " + String(lastSaveTime) + " ms ago");
    
    // แสดงการตั้งค่าที่โหลดได้
    Serial.println("\n🔄 === POWER RECOVERY - ENABLING ALL PREVIOUSLY ACTIVE CONTROLS ===");
    if (controlSettings.internal_fan_enabled) {
        Serial.println("✅ Internal Fan: ENABLED (ON: " + String(controlSettings.internal_fan_on_hour, 2) + "h, OFF: " + String(controlSettings.internal_fan_off_hour, 2) + "h)");
    }
    if (controlSettings.external_fan_enabled) {
        Serial.println("✅ External Fan: ENABLED (ON: " + String(controlSettings.external_fan_on_temp) + "°C, OFF: " + String(controlSettings.external_fan_off_temp) + "°C)");
    }
    if (controlSettings.light_enabled) {
        Serial.println("✅ Light: ENABLED (ON: " + String(controlSettings.light_on_hour, 2) + "h, OFF: " + String(controlSettings.light_off_hour, 2) + "h)");
    }
    if (controlSettings.co2_enabled) {
        Serial.println("✅ CO2: ENABLED (ON: " + String(controlSettings.co2_on_hour, 2) + "h, OFF: " + String(controlSettings.co2_off_hour, 2) + "h)");
    }
    if (controlSettings.ec_ph_enabled) {
        Serial.println("✅ EC/PH: ENABLED (Target EC: " + String(controlSettings.target_ec) + ", Target PH: " + String(controlSettings.target_ph) + ")");
    }
    if (controlSettings.cooling_enabled) {
        Serial.println("✅ Cooling: ENABLED (ON: " + String(controlSettings.cooling_on_temp) + "°C, OFF: " + String(controlSettings.cooling_off_temp) + "°C)");
    }
    if (controlSettings.circulation_enabled) {
        Serial.println("✅ Circulation Pump: ENABLED");
    }
    if (controlSettings.water_level_check_enabled) {
        Serial.println("✅ Water Level Check: ENABLED");
    }
    
    Serial.println("🚀 All recovered controls will work immediately in executeControlLogic()");
    Serial.println("===============================================\n");
    
    // 🔥 ทำงานทันทีหลังกู้คืน - ส่งคำสั่งไป Mega ทันที
    Serial.println("⚡ IMMEDIATE EXECUTION: Sending commands to Mega immediately after recovery...");
    
    // รีเซ็ต fanTimingSent flag เพื่อให้ส่งคำสั่งใหม่หลัง Power Recovery
    fanTimingSent = false;
    fanTimingSentTime = 0;
    Serial.println("🔄 Power Recovery: fanTimingSent reset to false");
    Serial.println("🔍 DEBUG: fanTimingSent = " + String(fanTimingSent ? "true" : "false"));
    Serial.println("🔍 DEBUG: fanTimingSentTime = " + String(fanTimingSentTime));
    Serial.println("📊 Internal Fan Settings Loaded:");
    Serial.println("   Enabled: " + String(controlSettings.internal_fan_enabled ? "YES" : "NO"));
    Serial.println("   Time: " + String(controlSettings.internal_fan_on_hour) + "h - " + String(controlSettings.internal_fan_off_hour) + "h");
    Serial.println("   Delays: ON=" + String(controlSettings.internal_fan_delay_on) + "s, OFF=" + String(controlSettings.internal_fan_delay_off) + "s");
    
    // ส่งคำสั่ง Internal Fan ทันทีถ้าเปิดใช้งาน
    if (controlSettings.internal_fan_enabled) {
        Serial.println("🌀 Internal Fan: Power Recovery - Fan is enabled");
        Serial.println("   ⏱️ Settings: ON=" + String(controlSettings.internal_fan_delay_on) + "s, OFF=" + String(controlSettings.internal_fan_delay_off) + "s");
        Serial.println("   ⏰ Time: " + String(controlSettings.internal_fan_on_hour) + "h - " + String(controlSettings.internal_fan_off_hour) + "h");
        
        // รอให้ Mega boot เสร็จก่อนส่งคำสั่ง
        Serial.println("⏳ Waiting for Mega2560 to be ready...");
        delay(3000); // รอ 3 วินาทีให้ Mega boot เสร็จ
        
        String timingCommand = "FAN_TIMING:K5," + String(controlSettings.internal_fan_delay_on) + "," + String(controlSettings.internal_fan_delay_off);
        
        // ส่งคำสั่งพร้อม retry mechanism
        bool commandSent = false;
        for (int attempt = 1; attempt <= 3; attempt++) {
            Serial2.println(timingCommand);
            Serial.println("🌀 Internal Fan: Ultra-Precise Timing sent to Mega2560 (Attempt " + String(attempt) + "/3)");
            Serial.println("   Command: " + timingCommand);
            
            // รอการตอบกลับจาก Mega
            unsigned long startTime = millis();
            while (millis() - startTime < 2000) { // รอ 2 วินาที
                if (Serial2.available()) {
                    String response = Serial2.readString();
                    response.trim();
                    if (response.indexOf("FAN_TIMING_OK") >= 0) {
                        Serial.println("✅ Internal Fan: Mega confirmed command received successfully!");
                        commandSent = true;
                        break;
                    } else if (response.indexOf("MEGA_OK") >= 0) {
                        Serial.println("📡 Mega is responding, retrying command...");
                        break;
                    }
                }
                delay(50);
            }
            
            if (commandSent) break;
            
            if (attempt < 3) {
                Serial.println("⚠️ No response from Mega, retrying in 1 second...");
                delay(1000);
            }
        }
        
        if (!commandSent) {
            Serial.println("❌ Internal Fan: Failed to send command after 3 attempts");
            Serial.println("   This may cause Internal Fan to not work until manual command is sent");
            Serial.println("   🔍 Debug: Check if Mega is receiving FAN_TIMING commands");
            Serial.println("   📡 Mega Connection Status: " + String(megaConnected ? "Connected" : "Disconnected"));
        } else {
            Serial.println("✅ Internal Fan: Command sent successfully to Mega");
            Serial.println("   🎯 Internal Fan should start cycling automatically");
        }
    }
    
    // ส่งคำสั่ง EC/PH ทันทีถ้าเปิดใช้งาน
    if (controlSettings.ec_ph_enabled) {
        Serial.println("🧪 EC/PH: Executing immediately after recovery...");
        
        // คำนวณ EC Error และส่งคำสั่งทันที
        float E_error = controlSettings.target_ec - ecValue;
        if (E_error > 0) {
            unsigned long ecPumpDuration = (unsigned long)(E_error * controlSettings.kof_ec * 1000);
            String ecPumpCommand = "PUMP_TIMING:EC," + String(ecPumpDuration);
            Serial2.println(ecPumpCommand);
            Serial.println("🧪 EC Pump: Ultra-Precise Timing sent to Mega2560");
            Serial.println("   Command: " + ecPumpCommand);
        } else if (E_error < 0) {
            // EC สูงเกินไป - ส่งคำสั่งปิดปั๊ม
            String ecStopCommand = "PUMP_TIMING:EC,0";
            Serial2.println(ecStopCommand);
            Serial.println("🧪 EC Pump STOP: Ultra-Precise Timing sent to Mega2560");
            Serial.println("   Command: " + ecStopCommand);
        }
        
        // คำนวณ PH Error และส่งคำสั่งทันที
        if (controlSettings.ph_pump_type == "ACID") {
            if (waterPH > controlSettings.target_ph) {
                unsigned long phPumpDuration = (unsigned long)(abs(waterPH - controlSettings.target_ph) * controlSettings.kof_ph * 1000);
                String phPumpCommand = "PUMP_TIMING:PH_ACID," + String(phPumpDuration);
                Serial2.println(phPumpCommand);
                Serial.println("🧪 PH Acid Pump: Ultra-Precise Timing sent to Mega2560");
                Serial.println("   Command: " + phPumpCommand);
            } else {
                // PH ต่ำกว่าหรือเท่ากับเป้าหมาย - ส่งคำสั่งปิดปั๊ม
                String phStopCommand = "PUMP_TIMING:PH_ACID,0";
                Serial2.println(phStopCommand);
                Serial.println("🧪 PH Acid STOP: Ultra-Precise Timing sent to Mega2560");
                Serial.println("   Command: " + phStopCommand);
            }
        } else if (controlSettings.ph_pump_type == "BASE") {
            if (waterPH < controlSettings.target_ph) {
                unsigned long phPumpDuration = (unsigned long)(abs(controlSettings.target_ph - waterPH) * controlSettings.kof_ph * 1000);
                String phPumpCommand = "PUMP_TIMING:PH_BASE," + String(phPumpDuration);
                Serial2.println(phPumpCommand);
                Serial.println("🧪 PH Base Pump: Ultra-Precise Timing sent to Mega2560");
                Serial.println("   Command: " + phPumpCommand);
            } else {
                // PH สูงกว่าหรือเท่ากับเป้าหมาย - ส่งคำสั่งปิดปั๊ม
                String phStopCommand = "PUMP_TIMING:PH_BASE,0";
                Serial2.println(phStopCommand);
                Serial.println("🧪 PH Base STOP: Ultra-Precise Timing sent to Mega2560");
                Serial.println("   Command: " + phStopCommand);
            }
        }
        
        // ตั้งค่าให้เริ่ม cycle ทันที
        ecphCycleActive = true;
        controlSettings.last_ec_ph_cycle = 0; // รีเซ็ตเวลาเพื่อให้เริ่มทันที
    }
    
    Serial.println("✅ All recovered commands sent to Mega immediately!");
}

void setup() {
    Serial.begin(115200);  // เริ่ม Serial Monitor
    delay(1000);
    
    // แสดงข้อความเริ่มต้น
    Serial.println("\n\n=================================");
    Serial.println("ESP32-S3-DevKitC-1 Hydroponics System");
    Serial.println("with BeeNeXT Display Integration");
    Serial.println("=================================");
    
    // ตั้งค่า Serial2 สำหรับการสื่อสารกับ Arduino Mega โดยระบุขา RX, TX ให้ชัดเจน
    Serial2.begin(115200, SERIAL_8N1, RXD2, TXD2);  // RX=18, TX=17 (ตามที่กำหนดไว้ด้านบน)

    // ล้าง buffer เริ่มต้น
    while (Serial2.available() > 0) {
        Serial2.read();
    }

    // === MUTUAL RESET PIN SETUP ===
    pinMode(MEGA_RESET_PIN, OUTPUT);
    pinMode(MEGA_STATUS_PIN, INPUT_PULLUP);
    digitalWrite(MEGA_RESET_PIN, HIGH); // เริ่มต้นเป็น HIGH
    
    // ตั้งค่า Pin สำหรับอุปกรณ์ (สำรองไว้ - ไม่ใช้ในระบบปัจจุบัน)
    // *** หมายเหตุ: ระบบใช้ relay ผ่าน Arduino Mega แทน ***
    pinMode(fan_internal_pin, OUTPUT);
    pinMode(fan_external_pin, OUTPUT);
    pinMode(light_pin, OUTPUT);
    pinMode(co2_pin, OUTPUT);
    pinMode(agitatorPumpPin, OUTPUT); // ปั๊มกวนสาร
    pinMode(ecPumpPin, OUTPUT);       // ปั๊ม EC
    pinMode(phPumpPin, OUTPUT);       // ปั๊ม PH
    pinMode(cooling_pump_pin, OUTPUT); // ปั๊มน้ำทำความเย็น (เพิ่มใหม่)

    // ปิดทุกอุปกรณ์เริ่มต้น (สำรองไว้ - ไม่ใช้ในระบบปัจจุบัน)
    digitalWrite(fan_internal_pin, LOW);
    digitalWrite(fan_external_pin, LOW);
    digitalWrite(light_pin, LOW);
    digitalWrite(co2_pin, LOW);
    digitalWrite(agitatorPumpPin, LOW);
    digitalWrite(ecPumpPin, LOW);
    digitalWrite(phPumpPin, LOW);
    digitalWrite(cooling_pump_pin, LOW);

    // Initialize BeeNeXT Display
    LCD.begin(mqtt_server, mqtt_port, mqtt_username, mqtt_password, beeNeXTCallback);
    
    // หมายเหตุ: BeeNeXT library จะแสดง debug messages ของตัวเอง
    // ซึ่งไม่สามารถปิดได้จากโค้ดนี้
    
    // Subscribe BeeNeXT topics to receive data from our own sensor publishing
    char beeNeXTDataTopic[64];
    sprintf(beeNeXTDataTopic, "cabinets/%s/data", cabinetId);
    LCD.subscribe(beeNeXTDataTopic);
    
    beeNeXTConnected = true;
    
    // ส่งข้อมูลเริ่มต้นไปยัง BeeNeXT ทันที
    updateBeeNeXTData();
    sendToBeeNeXTBatch(); // ส่งข้อมูลทั้งหมดครั้งแรก

    // ===== POWER RECOVERY SYSTEM =====
    // โหลดการตั้งค่าที่บันทึกไว้จาก NVS (หลังไฟดับ) - ย้ายไปหลังได้รับข้อมูลเซ็นเซอร์
    // loadControlSettings(); // ย้ายไปเรียกหลังจากได้รับข้อมูลเซ็นเซอร์จาก Mega2560

    // เชื่อมต่อ WiFi แบบมีการแสดงความคืบหน้า
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    
    // รอการเชื่อมต่อ WiFi พร้อมแสดงจุด
    unsigned long wifiStartTime = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - wifiStartTime < 30000) {
        delay(500);
        Serial.print(".");
    }
    Serial.println();
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("✅ WiFi Connected!");
        Serial.println("IP Address: " + WiFi.localIP().toString());
    }

    // ทดสอบการเชื่อมต่อกับ Arduino Mega (ปลอดภัยใน setup เพราะ pumps ยังไม่ทำงาน)
    for (int i = 0; i < 3; i++) {  // ลองทดสอบ 3 ครั้ง
        Serial2.println("ESP32_TEST");
        
        // รอการตอบกลับไม่เกิน 1 วินาที
        unsigned long startTime = millis();
        while (millis() - startTime < 1000) {
            if (Serial2.available() > 0) {
                String response = Serial2.readStringUntil('\n');
                if (response.indexOf("MEGA_OK") >= 0) {
                    Serial.println("✅ Arduino Mega Connected!");
                    megaConnected = true;
                    lastMegaComm = millis();
                    break;
                }
            }
            delay(10);
        }
        
        if (megaConnected) {
            break;
        }
        
        delay(1000);
    }

    // ตั้งค่า MQTT
    client.setServer(mqtt_server, mqtt_port);
    client.setCallback(callback);
    
    // เชื่อมต่อ MQTT ถ้า WiFi เชื่อมต่อแล้ว
    if (WiFi.status() == WL_CONNECTED) {
        connectToMQTT();
        
        // ส่งข้อมูลไปยัง BeeNeXT ทันทีหลังจากเชื่อมต่อ MQTT สำเร็จ
        if (beeNeXTConnected) {
            sendToBeeNeXTBatch();
        }
    }
    
    // เริ่มต้นระบบ Mutual Reset
    lastMegaHeartbeat = millis();
    lastHeartbeatSent = millis();
    
    Serial.println("\n--- เริ่มต้นระบบ Mutual Reset ---");
    Serial.println("ESP32 → Mega2560: GPIO 4 (Reset)");
    Serial.println("Mega2560 → ESP32: Digital 5 (Reset)");
    Serial.println("Heartbeat Interval: 10s, Timeout: 15s");
    
    Serial.println("\n🚀 System Ready - Monitoring MQTT Control Commands");
}

void loop() {
    currentMillis = millis();  // อัพเดตเวลาในขณะนี้

    // อัพเดท BeeNeXT (สำคัญมาก!) - เรียกบ่อยขึ้นเพื่อความเร็ว
    BeeNeXT.update();
    
    // ส่งข้อมูลไปยัง BeeNeXT ทันทีเมื่อมีข้อมูลใหม่ (เรียลไทม์) - บังคับส่งทุกครั้ง
    if (hasNewSensorData && beeNeXTConnected && unixTimestamp != 0) {
        updateBeeNeXTData(); // อัปเดตข้อมูลก่อนส่ง
        sendToBeeNeXTBatch(); // ใช้ batch แทน optimized เพื่อความแน่ใจ
        hasNewSensorData = false; // รีเซ็ต flag หลังจากส่งแล้ว
    }
    
    // เชื่อมต่อกับ WiFi ถ้ายังไม่เชื่อมต่อ
    if (WiFi.status() != WL_CONNECTED) {
        static unsigned long lastWiFiRetry = 0;
        if (currentMillis - lastWiFiRetry >= 30000) { // พยายามเชื่อมต่อ WiFi ทุก 30 วินาที
            lastWiFiRetry = currentMillis;
            WiFi.begin(ssid, password);
        }
    } 
    
    // เชื่อมต่อกับ MQTT ถ้ายังไม่เชื่อมต่อ และ WiFi เชื่อมต่อแล้ว
    if (WiFi.status() == WL_CONNECTED && !client.connected()) {
        static unsigned long lastReconnectAttempt = 0;
        if (currentMillis - lastReconnectAttempt >= mqttReconnectInterval) {
            lastReconnectAttempt = currentMillis;
            connectToMQTT();
        }
    }
    
    // เรียกฟังก์ชัน loop() บ่อยๆ เพื่อรับ MQTT messages
    if (client.connected()) {
        client.loop();
    }
    
    // ร้องขอข้อมูลจาก Arduino Mega เป็นระยะ (เพิ่มส่วนนี้)
    requestDataFromMega();
    
    // ตรวจสอบว่ามีข้อมูลจาก Arduino Mega หรือไม่
    if (currentMillis - lastMegaDataCheckTime >= megaDataCheckInterval) {
        lastMegaDataCheckTime = currentMillis;
        receiveDataFromMega();
    }
    
    // ตรวจสอบสถานะการเชื่อมต่อกับ Arduino Mega
    checkMegaConnection();

    // === MUTUAL RESET SYSTEM ===
    sendHeartbeat();
    checkMegaHeartbeat();

    // ดำเนินการควบคุมอย่างต่อเนื่องตามการตั้งค่าจาก MQTT (ระบบใหม่)
    executeControlLogic();

    // ส่งสถานะ output ไปยัง MQTT เป็นระยะ
    if (currentMillis - lastOutputStatusTime >= outputStatusInterval && client.connected() && unixTimestamp != 0) {
        lastOutputStatusTime = currentMillis;
        // publishOutputStatus();
        publishSimpleOutputStatus();
    }

    // ประมวลผล batch commands
    processBatchCommands();

    // ส่งข้อมูลเซ็นเซอร์เร็วมาก ทุกๆ 500ms โดยไม่ต้องรอข้อมูลใหม่
    if (currentMillis - lastSensorPublishTime >= sensorPublishInterval && client.connected() && unixTimestamp != 0) {
        lastSensorPublishTime = currentMillis;
        publishAllSensorData();
        
        // อัปเดตข้อมูล BeeNeXT (เก็บไว้ใน struct)
        updateBeeNeXTData();
    }
    
    // ส่งข้อมูลไปยัง BeeNeXT แบบ optimized ทุกๆ 50ms (เร็วมากสำหรับเรียลไทม์)
    if (currentMillis - lastBeeNeXTUpdateTime >= beeNeXTUpdateInterval && beeNeXTConnected && unixTimestamp != 0) {
        lastBeeNeXTUpdateTime = currentMillis;
        
        // ส่งข้อมูลแบบ optimized (เฉพาะที่เปลี่ยนแปลง)
        sendToBeeNeXTOptimized();
        
        // ส่งข้อมูลแบบ forced update ทุก 500ms เพื่อให้แน่ใจว่าข้อมูลถูกส่งเร็วขึ้น
        static unsigned long lastForcedUpdate = 0;
        if (currentMillis - lastForcedUpdate >= 500) {
            lastForcedUpdate = currentMillis;
            updateBeeNeXTData(); // อัปเดตข้อมูลก่อนส่ง
            sendToBeeNeXTBatch(); // ส่งข้อมูลทั้งหมดเพื่อให้แน่ใจ
        }
        
        // แสดงสถานะการส่งข้อมูล BeeNeXT (ทุก 5 วินาที)
        static unsigned long lastBeeNeXTStatusTime = 0;
        if (currentMillis - lastBeeNeXTStatusTime >= 5000) {
            lastBeeNeXTStatusTime = currentMillis;
            Serial.println("📺 BeeNeXT: Optimized data sent - CO2:" + String(beeNeXTData.co2) + 
                         ", EC:" + String(beeNeXTData.ec, 2) + ", PH:" + String(beeNeXTData.ph, 2) + 
                         ", Temp:" + String(beeNeXTData.airTemp, 1) + "°C");
        }
    }

    // ตรวจสอบสถานะของปั๊มกวนสาร (non-blocking)
    if (agitatorPumpRunning && (currentMillis - agitatorPumpStartTime >= agitatorPumpDelay)) {
        digitalWrite(agitatorPumpPin, LOW);  // ปิดปั๊มกวนสาร
        agitatorPumpRunning = false;  // กำหนดสถานะว่าปั๊มหยุดทำงาน
        unsigned long runTime = currentMillis - agitatorPumpStartTime;
        Serial.println("Stop Agitator Pump after (ms): " + String(runTime));
    }

    // ตรวจสอบสถานะของปั๊ม EC (non-blocking) - ลบออกเพราะจัดการใน relay command แล้ว
    /*
    if (ecPumpRunning && ecPumpDuration > 0 && ecPumpStartTime > 0) {
        unsigned long elapsedTime = currentMillis - ecPumpStartTime;
        if (elapsedTime >= ecPumpDuration) {
            digitalWrite(ecPumpPin, LOW);  // ปิดปั๊ม EC
            ecPumpRunning = false;  // กำหนดสถานะว่าปั๊มหยุดทำงาน
            Serial.println("🧪 EC Pump: STOPPED after " + String(elapsedTime) + " ms (Duration: " + String(ecPumpDuration) + " ms)");
            
            // ส่งคำสั่งปิด relay K7
            String relayCommand = "RELAY:00000000";
            Serial2.println(relayCommand);
            Serial.println("🔌 Sent EC pump OFF relay command: " + relayCommand);
        }
    }
    */

    // ตรวจสอบสถานะของปั๊ม PH (non-blocking) - ลบออกเพราะจัดการใน relay command แล้ว
    /*
    if (phPumpRunning && phPumpDuration > 0 && phPumpStartTime > 0) {
        unsigned long elapsedTime = currentMillis - phPumpStartTime;
        if (elapsedTime >= ecPumpDuration) {
            digitalWrite(phPumpPin, LOW);  // ปิดปั๊ม PH
            phPumpRunning = false;  // กำหนดสถานะว่าปั๊มหยุดทำงาน
            Serial.println("🧪 PH Pump: STOPPED after " + String(elapsedTime) + " ms (Duration: " + String(phPumpDuration) + " ms)");
            
            // สร้างคำสั่งปิด relay K6
            String relayCommand = "RELAY:00000000";
            Serial2.println(relayCommand);
            Serial.println("🔌 Sent PH pump OFF relay command: " + relayCommand);
        }
    }
    */
    
    // ลบ delay ออกเพื่อความเร็วสูงสุด (non-blocking loop)
    // delay(1); // ลบออกเพื่อให้ BeeNeXT แสดงผลเร็วขึ้น
}

