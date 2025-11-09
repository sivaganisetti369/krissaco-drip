
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <FirebaseESP32.h>
#include <time.h>

// WiFi Credentials
const char* ssid = "G";       // Replace with your actual WiFi SSID
const char* password = "888GAN123ga"; // Replace with your actual WiFi password

// MQTT Broker
const char* mqtt_server = "test.mosquitto.org";  // Change for your broker

// Firebase Credentials
#define DATABASE_URL "drip-f6094-default-rtdb.europe-west1.firebasedatabase.app"
#define API_KEY "AIzaSyDAmQk6SSBVy_YloLPSl7bN52W3Qu4Fh90"  // Replace with your Web API key from Firebase console

// NTP Server for time synchronization
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 25200;    // Adjust based on your timezone (in seconds) - set to UTC+7 for Asia/Southeast1
const int   daylightOffset_sec = 0;   // Adjust for daylight saving (in seconds)

// Firebase objects
FirebaseData firebaseData;
FirebaseConfig fbConfig;
FirebaseAuth fbAuth;

// WiFi and MQTT clients
WiFiClient espClient;
PubSubClient client(espClient);

// Sensor Pins
#define DHTPIN 4
#define DHTTYPE DHT11
#define MOISTURE_PIN 34
#define RELAY_PIN 5
#define SerialPort Serial2  // UART2 for NPK Sensor

// Moisture Threshold
#define MOISTURE_THRESHOLD 30

DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// MQTT Topics
#define MQTT_TOPIC "/sensor/npk_data"

// NPK Sensor Queries
uint8_t npkQuery[] = {0x01, 0x03, 0x00, 0x1E, 0x00, 0x03, 0x65, 0xCD};
uint8_t phQuery[] = {0x01, 0x03, 0x00, 0x06, 0x00, 0x01, 0x64, 0x0B};

// Previous Values
int prevN = -1, prevP = -1, prevK = -1;
float prevPH = -1.0;

// Data upload interval to Firebase (in milliseconds)
unsigned long previousFirebaseMillis = 0;
const long firebaseInterval = 30000;  // Upload to Firebase every 30 seconds for testing

// Function declarations
void connectMQTT();
int getNPKValue(int index);
float getPHValue();
String getFormattedDate();
void uploadToFirebase(float temperature, float humidity, float moisture, int N, int P, int K, float pH);

void setup() {
    Serial.begin(115200);
    SerialPort.begin(9600, SERIAL_8N1, 16, 17);

    Wire.begin();
    dht.begin();
    lcd.init();
    lcd.backlight();
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, LOW);

    // Connect WiFi
    Serial.println("Connecting to WiFi...");
    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("\nConnected to WiFi");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());

    // Initialize time
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

    // MQTT Setup
    client.setServer(mqtt_server, 1883);
    connectMQTT();

    // Firebase Setup
    Serial.println("Setting up Firebase with service account...");
    fbConfig.api_key = API_KEY;
    fbConfig.database_url = DATABASE_URL;

    // Service account authentication
    fbConfig.service_account.data.client_email = "firebase-adminsdk-fbsvc@drip-f6094.iam.gserviceaccount.com";
    fbConfig.service_account.data.project_id = "drip-f6094";
    fbConfig.service_account.data.private_key = "-----BEGIN PRIVATE KEY-----\nMIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQCsbrH9nJjZ98xD\nAj27mQTlRZ81OFbu1J+QrlFxksRZsF4U/S4nuFyhuANOwP5jB2gYSCi/FWNdYZ8A\nFKKGdRvjHvXkk3ii+qwbCNMabX9tFQeYSMkYGdsMPDzFBImnhhot9MKTK0uh0IBJ\n542rP8nuwI31+F80T4kQWiSltigNvMdjnxu0PWoMIBLdZyokweYs9VWugkdIrBWJ\nUaq2j7bCd6DtqCUQZTBSl7EEm4fT7FdO33fO4jpVuboKk+h/0Kf+0DnmCN1/cZqc\nKL4pEEu9qJiCcFSVwfTJvRw5G8Qfk3EUDpm6Uq1du6TQHH8UnGdvOQMN7NvlO+84\n/0NMzSfFAgMBAAECggEABg7bjQP38Mx+bipBffpJzD5OciG5GCn7MyuUq+9Sm64R\nGB6vBPE6u+nJn/Yy2crUUuoSGGiJdans2qVe8mdh4/BeBjpSJjO1YTvFouuO6weu\nnSCNhB3AbuUc43Ud2vdgqxWq0l3WiehX4YDTnt0eXJeCRU6FFcLnl137ZKEKNjVJ\nbpM11Q7FowCN7pu8bO0Dyx9prSkrRP9wfhJUnmgd8iXdcHeT65oBLx8a0mF9Hu/g\nTz5a+CE/NKAozUjTXE4mAto70qxc3OVfZEmgIT4X1dZtY8f0JxxgiFUGfrijV3I2\nR2090WUPaws1Cc3UDXUYsH179tqXIk3Ag6V+R/uZwQKBgQDTrEc9GHcuBC3Vr+Km\nxjhK8xfN9myh0rElD6meju/1PsckJNAEfuF9XBod5XwipywvD3393/AIwMe2hZ9S\nlskDamqcSG3eGVFbnl3beNE0Vt53rxomo3LpQsVH+/5GksCmWd6nhe2ZAS/3fe2l\ncpoIZfxJWPIvRKfljDX0BAq5YQKBgQDQir4rLyLwnj69k574mCMgWl0UeB2ai9wy\nvUaS8Dp78I8faLllwpw9JmDlSavgGK6siulf3MyTjHRwpvagWNLoH6CF/977eo66\n/65D0mkcMKtqkpbzgy1zoJblcdtiheyPuqE3Axk3tM+2U12B7tILscWnKEU5Zbgj\nF3dR5lHU5QKBgF1ZLpmM/pI2mZgRVx1BcXXsOuVD9ahv6Ft1ytH4K262XtBbw7kX\n042bXpEssU/+9YdTh7a8WXkiu3CNATRE9yUgex+s+XbnJ3AGKVIut+QjIz0Y5amA\nj567KZGTWhH5iihSndS3RY8ibOryiClcnv1xLI+UQEoENx8OdITGe4xBAoGAcc5V\ni5GUusVRLfoCtl2oRb6qr0IBvdZ3m8UJX6Tz9bFJGfX3v13eD80C8f4rawdtQ8In\nK+Z+SkNLRDMJwmXW61BfNOF3Gbw/ajOgMWkBbZ3t3iITeN7sjf5keuCQvgqiF6nc\n0v3A5FKrTC/ghskDHditKdTjOjiVrajft/U+UTUCgYEAzASL7WFdkuJEOleOFHvo\nWhIqi7ifgY+k1Yr6WACwMTpkRLzdsbpP93uonMeCzvyhuRep6kEGsjdU1EZOh2jK\n0u8S9AjWhioiFUTBUSNYhr+3aR1k8GNqxJm3UQzc/psSTXKPQKsheZRw06oy1npo\nb+KJv6b6HLc43IFzPltWPB8=\n-----END PRIVATE KEY-----\n";

    // Begin Firebase connection
    Firebase.begin(&fbConfig, &fbAuth);
    Firebase.reconnectWiFi(true);
    
    // Test Firebase connection
    Serial.println("Testing Firebase connection...");
    if (Firebase.ready()) {
        if (Firebase.setString(firebaseData, "/test", "ESP32 connected at " + String(millis()))) {
            Serial.println("Test data uploaded successfully");
        } else {
            Serial.println("Test data upload failed");
            Serial.println("Reason: " + firebaseData.errorReason());
        }
    } else {
        Serial.println("Firebase not ready. Check your configuration.");
    }
    
    Serial.println("Firebase setup complete");
}

void loop() {
    unsigned long currentMillis = millis();
    
    if (!client.connected()) {
        connectMQTT();
    }
    client.loop();

    // Read Sensors
    float temperature = dht.readTemperature();
    float humidity = dht.readHumidity();
    int moistureValue = analogRead(MOISTURE_PIN);
    float moisturePercentage = map(moistureValue, 4095, 1500, 0, 100);
    moisturePercentage = constrain(moisturePercentage, 0, 100);
    
    int N = getNPKValue(0);
    int P = getNPKValue(1);
    int K = getNPKValue(2);
    float pH = getPHValue();

    // Use previous values if new readings fail
    if (N == -1) N = prevN;
    if (P == -1) P = prevP;
    if (K == -1) K = prevK;
    if (pH == -1.0) pH = prevPH;

    prevN = N;
    prevP = P;
    prevK = K;
    prevPH = pH;

    // Control Relay (Pump)
    if (moisturePercentage < MOISTURE_THRESHOLD) {
        digitalWrite(RELAY_PIN, HIGH);
    } else {
        digitalWrite(RELAY_PIN, LOW);
    }

    // JSON Payload for MQTT
    String payload = "{";
    payload += "\"N\":" + String(N) + ",";
    payload += "\"P\":" + String(P) + ",";
    payload += "\"K\":" + String(K) + ",";
    payload += "\"pH\":" + String(pH) + ",";
    payload += "\"temperature\":" + String(temperature) + ",";
    payload += "\"humidity\":" + String(humidity) + ",";
    payload += "\"moisture\":" + String(moisturePercentage);
    payload += "}";

    // Publish Data to MQTT
    client.publish(MQTT_TOPIC, payload.c_str());

    // Display on LCD
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("T:"); lcd.print(temperature); lcd.print("C");
    lcd.setCursor(9, 0);
    lcd.print("H:"); lcd.print(humidity); lcd.print("%");
    lcd.setCursor(0, 1);
    lcd.print("M:"); lcd.print(moisturePercentage); lcd.print("%");
    lcd.setCursor(9, 1);
    lcd.print("pH:"); lcd.print(pH, 1);
    
    // Upload data to Firebase at specified intervals
    if (currentMillis - previousFirebaseMillis >= firebaseInterval) {
        previousFirebaseMillis = currentMillis;
        Serial.println("Time to upload to Firebase...");
        uploadToFirebase(temperature, humidity, moisturePercentage, N, P, K, pH);
    }
    
    delay(2000);
}

// Function to Connect to MQTT Broker
void connectMQTT() {
    while (!client.connected()) {
        Serial.print("Connecting to MQTT...");
        if (client.connect("ESP32_Client")) {
            Serial.println("Connected to MQTT!");
        } else {
            Serial.print("Failed, rc=");
            Serial.print(client.state());
            Serial.println(" Trying again in 5 seconds...");
            delay(5000);
        }
    }
}

// Function to get NPK values
int getNPKValue(int index) {
    SerialPort.flush();
    SerialPort.write(npkQuery, sizeof(npkQuery));
    delay(300);

    if (SerialPort.available() >= 11) {
        uint8_t npkResponse[11];
        SerialPort.readBytes(npkResponse, sizeof(npkResponse));

        if (npkResponse[0] == 0x01 && npkResponse[1] == 0x03) {
            return (npkResponse[3 + (index * 2)] << 8) | npkResponse[4 + (index * 2)];
        }
    }
    return -1;
}

// Function to get pH value
float getPHValue() {
    SerialPort.flush();
    SerialPort.write(phQuery, sizeof(phQuery));
    delay(300);

    if (SerialPort.available() >= 7) {
        uint8_t phResponse[7];
        SerialPort.readBytes(phResponse, sizeof(phResponse));

        if (phResponse[0] == 0x01 && phResponse[1] == 0x03) {
            return ((phResponse[3] << 8) | phResponse[4]) / 100.0;
        }
    }
    return -1.0;
}

// Function to get timestamp
String getFormattedDate() {
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo)) {
        Serial.println("Failed to obtain time");
        return String(millis()); // Fallback to millis if NTP fails
    }
    char timeStringBuff[20]; // Buffer big enough for YYYY-MM-DD_HH-MM-SS
    strftime(timeStringBuff, sizeof(timeStringBuff), "%Y-%m-%d_%H-%M-%S", &timeinfo);
    return String(timeStringBuff);
}

// Function to upload data to Firebase
void uploadToFirebase(float temperature, float humidity, float moisture, int N, int P, int K, float pH) {
    Serial.println("uploadToFirebase function called");
    
    if (isnan(temperature) || isnan(humidity)) {
        Serial.println("Failed to read from DHT sensor!");
        return;
    }
    
    // Check if Firebase is ready
    if (!Firebase.ready()) {
        Serial.println("Firebase not ready, upload skipped");
        return;
    }
    
    // Get timestamp
    String timestamp = getFormattedDate();
    unsigned long epochTime = time(NULL);
    
    // Create path with timestamp
    String path = "/sensor_data/" + String(epochTime);
    
    Serial.println("Uploading to Firebase...");
    
    // Upload data to Firebase - handle each upload with its own error check
    bool success = true;
    
    if (Firebase.setFloat(firebaseData, path + "/temperature", temperature)) {
        Serial.println("Temperature data uploaded");
    } else {
        Serial.println("Temperature data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setFloat(firebaseData, path + "/humidity", humidity)) {
        Serial.println("Humidity data uploaded");
    } else {
        Serial.println("Humidity data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setFloat(firebaseData, path + "/moisture", moisture)) {
        Serial.println("Moisture data uploaded");
    } else {
        Serial.println("Moisture data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setInt(firebaseData, path + "/nitrogen", N)) {
        Serial.println("Nitrogen data uploaded");
    } else {
        Serial.println("Nitrogen data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setInt(firebaseData, path + "/phosphorus", P)) {
        Serial.println("Phosphorus data uploaded");
    } else {
        Serial.println("Phosphorus data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setInt(firebaseData, path + "/potassium", K)) {
        Serial.println("Potassium data uploaded");
    } else {
        Serial.println("Potassium data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setFloat(firebaseData, path + "/pH", pH)) {
        Serial.println("pH data uploaded");
    } else {
        Serial.println("pH data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setString(firebaseData, path + "/readableTime", timestamp)) {
        Serial.println("Timestamp data uploaded");
    } else {
        Serial.println("Timestamp data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (Firebase.setInt(firebaseData, path + "/timestamp", epochTime)) {
        Serial.println("Epoch time data uploaded");
    } else {
        Serial.println("Epoch time data upload failed");
        Serial.println("Reason: " + firebaseData.errorReason());
        success = false;
    }
    
    if (success) {
        Serial.println("All data uploaded to Firebase successfully");
    } else {
        Serial.println("Some data failed to upload to Firebase");
    }
}s