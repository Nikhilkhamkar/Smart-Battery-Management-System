/****************************************************
      TASK 6
 Executive Battery Intelligence Dashboard
 ESP32 + Blynk + Intelligent Battery Monitoring
****************************************************/

//====================== BLYNK ======================

#define BLYNK_TEMPLATE_ID "TMPL3Dnj_tAKH"
#define BLYNK_TEMPLATE_NAME "Executive Battery Intelligence Dashboard"
#define BLYNK_AUTH_TOKEN "hmKp1e9bqIRg5OPvR1MLVa9W8zqFJjgY"

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

char ssid[] = "Wokwi-GUEST";
char pass[] = "";

LiquidCrystal_I2C lcd(0x27,16,2);

//====================== PINS ======================

const int cellPins[4]={34,35,32,33};

const int relayPin=18;
const int buzzerPin=19;

const int greenLED=25;
const int yellowLED=26;
const int redLED=27;

//====================== LIMITS ======================

const float LOW_VOLTAGE=3.2;
const float OVER_VOLTAGE=4.2;

const float VOLTAGE_CHANGE=0.05;

//====================== BATTERY ======================

float cell[4];
float previousCell[4];

float averageVoltage;
float highestVoltage;
float lowestVoltage;
float imbalance;

int strongestCell;
int weakestCell;

//====================== RUNTIME ======================

enum RuntimeMode
{
    NORMAL,
    DEGRADED,
    FAILSAFE,
    SHUTDOWN
};

RuntimeMode mode=NORMAL;
RuntimeMode previousMode=NORMAL;

String faultMessage="NONE";

bool relayState=true;
bool buzzerState=false;

//====================== TASK 6 ======================

String recommendation="Battery Healthy";
String riskLevel="LOW";

String previousFault="NONE";

int faultCounter=0;

//====================== LCD ======================

int screen=0;

unsigned long sensorTimer=0;
unsigned long lcdTimer=0;
unsigned long screenTimer=0;
unsigned long buzzerTimer=0;
unsigned long wifiTimer=0;

//====================== WIFI ======================

bool wifiConnected=false;

//====================== FAULT LOG ======================

struct Log
{
    unsigned long time;
    String message;
};

Log logs[20];

int logIndex=0;

void addLog(String msg)
{
    if(logIndex<20)
    {
        logs[logIndex].time=millis()/1000;
        logs[logIndex].message=msg;
        logIndex++;
    }
}

//====================== CLOUD EVENT QUEUE ======================

struct CloudEvent
{
    String event;
    float value;
};

CloudEvent eventQueue[30];

int queueFront=0;
int queueRear=0;

//====================== QUEUE ======================

void addEvent(String event,float value)
{
    if(queueRear<30)
    {
        eventQueue[queueRear].event=event;
        eventQueue[queueRear].value=value;
        queueRear++;
    }
}

//====================== WIFI STATUS ======================

void checkWiFi()
{
    wifiConnected=(WiFi.status()==WL_CONNECTED);
}

//====================== WIFI RECONNECT ======================

void reconnectWiFi()
{
    if(WiFi.status()!=WL_CONNECTED)
    {
        Serial.println("Reconnecting WiFi...");
        WiFi.begin(ssid,pass);
    }
}

//====================== SYNC EVENTS ======================

void syncEvents()
{
    if(!wifiConnected)
        return;

    while(queueFront<queueRear)
    {
        Blynk.virtualWrite(V9,eventQueue[queueFront].value);
        queueFront++;
    }

    queueFront=0;
    queueRear=0;
}

//====================== SIGNAL QUALITY ======================

void sendRSSI()
{
    if(!wifiConnected)
        return;

    Blynk.virtualWrite(V10,WiFi.RSSI());
}

//====================== READ VOLTAGE ======================

float readVoltage(int pin)
{
    int adc=analogRead(pin);

    return 3.0+((float)adc/4095.0)*1.2;
}

//====================== READ CELLS ======================

void readCells()
{
    for(int i=0;i<4;i++)
    {
        cell[i]=readVoltage(cellPins[i]);
    }
}

//====================== BATTERY ANALYTICS ======================

void calculateBattery()
{
    averageVoltage=0;

    highestVoltage=cell[0];
    lowestVoltage=cell[0];

    strongestCell=1;
    weakestCell=1;

    for(int i=0;i<4;i++)
    {
        averageVoltage+=cell[i];

        if(cell[i]>highestVoltage)
        {
            highestVoltage=cell[i];
            strongestCell=i+1;
        }

        if(cell[i]<lowestVoltage)
        {
            lowestVoltage=cell[i];
            weakestCell=i+1;
        }
    }

    averageVoltage/=4.0;

    imbalance=((highestVoltage-lowestVoltage)/averageVoltage)*100.0;
}
//====================== RUNTIME MANAGER ======================

void runtimeManager()
{
    previousMode = mode;

    mode = NORMAL;
    faultMessage = "NONE";

    int lowCount = 0;
    int overCount = 0;

    for(int i=0;i<4;i++)
    {
        if(cell[i] < LOW_VOLTAGE)
            lowCount++;

        if(cell[i] > OVER_VOLTAGE)
            overCount++;
    }

    if(lowCount==1 || overCount==1)
    {
        mode = DEGRADED;
        faultMessage = "Minor Fault";
    }

    if(lowCount>=2 || overCount>=2)
    {
        mode = FAILSAFE;
        faultMessage = "Battery Fault";
    }

    if(lowCount>=3 || overCount>=3)
    {
        mode = SHUTDOWN;
        faultMessage = "Shutdown";
    }

    if(imbalance>8)
    {
        mode = FAILSAFE;
        faultMessage = "Imbalance";
    }

    if(mode!=previousMode)
    {
        addLog(faultMessage);

        if(faultMessage!=previousFault)
        {
            faultCounter++;
            previousFault=faultMessage;
        }

        if(wifiConnected)
        {
            Blynk.virtualWrite(V8,(int)mode);
            Blynk.virtualWrite(V11,faultMessage);
            Blynk.virtualWrite(V14,faultCounter);
        }
        else
        {
            addEvent("MODE",(float)mode);
        }
    }
}

//====================== RELAY ======================

void updateRelay()
{
    relayState=(mode==NORMAL || mode==DEGRADED);

    digitalWrite(relayPin,relayState);
}

//====================== PHYSICAL LEDs ======================

void updateLEDs()
{
    digitalWrite(redLED,LOW);
    digitalWrite(yellowLED,LOW);
    digitalWrite(greenLED,LOW);

    switch(mode)
    {
        case NORMAL:
            digitalWrite(greenLED,HIGH);
            break;

        case DEGRADED:
            digitalWrite(yellowLED,HIGH);
            break;

        case FAILSAFE:
        case SHUTDOWN:
            digitalWrite(redLED,HIGH);
            break;
    }

    // ---------- Blynk LED Widgets ----------

    if(wifiConnected)
    {
        Blynk.virtualWrite(V15,(mode==NORMAL));

        Blynk.virtualWrite(V16,(mode==DEGRADED));

        Blynk.virtualWrite(V17,(mode==FAILSAFE || mode==SHUTDOWN));
    }
}

//====================== BUZZER ======================

void updateBuzzer()
{
    if(mode==FAILSAFE)
    {
        if(millis()-buzzerTimer>300)
        {
            buzzerTimer=millis();

            buzzerState=!buzzerState;

            digitalWrite(buzzerPin,buzzerState);
        }
    }

    else if(mode==SHUTDOWN)
    {
        digitalWrite(buzzerPin,HIGH);
    }

    else
    {
        digitalWrite(buzzerPin,LOW);
    }
}

//====================== EXECUTIVE RECOMMENDATION ======================

void updateRecommendation()
{
    switch(mode)
    {
        case NORMAL:

            recommendation="Battery Healthy";
            riskLevel="LOW";

            break;

        case DEGRADED:

            recommendation="Monitor Battery";

            riskLevel="MEDIUM";

            break;

        case FAILSAFE:

            recommendation="Inspect Immediately";

            riskLevel="HIGH";

            break;

        case SHUTDOWN:

            recommendation="Disconnect Battery";

            riskLevel="CRITICAL";

            break;
    }

    if(wifiConnected)
    {
        Blynk.virtualWrite(V12,recommendation);

        Blynk.virtualWrite(V13,riskLevel);

        Blynk.virtualWrite(V14,faultCounter);
    }
}

//====================== SMART TELEMETRY ======================

void sendTelemetry()
{
    if(!wifiConnected)
        return;

    for(int i=0;i<4;i++)
    {
        if(abs(cell[i]-previousCell[i])>=VOLTAGE_CHANGE)
        {
            previousCell[i]=cell[i];

            Blynk.virtualWrite(i,cell[i]);
        }
    }

    static float prevAverage=0;

    if(abs(prevAverage-averageVoltage)>=0.05)
    {
        prevAverage=averageVoltage;

        Blynk.virtualWrite(V4,averageVoltage);
    }

    static float prevImbalance=0;

    if(abs(prevImbalance-imbalance)>=0.5)
    {
        prevImbalance=imbalance;

        Blynk.virtualWrite(V5,imbalance);
    }

    static int prevStrong=0;

    if(prevStrong!=strongestCell)
    {
        prevStrong=strongestCell;

        Blynk.virtualWrite(V6,strongestCell);
    }

    static int prevWeak=0;

    if(prevWeak!=weakestCell)
    {
        prevWeak=weakestCell;

        Blynk.virtualWrite(V7,weakestCell);
    }

    Blynk.virtualWrite(V9,queueRear);

    sendRSSI();

    updateRecommendation();
}
//====================== LCD SCREENS ======================

void screenVoltage()
{
    lcd.setCursor(0,0);
    lcd.print("C1:");
    lcd.print(cell[0],1);
    lcd.print(" C2:");
    lcd.print(cell[1],1);

    lcd.setCursor(0,1);
    lcd.print("C3:");
    lcd.print(cell[2],1);
    lcd.print(" C4:");
    lcd.print(cell[3],1);
}

void screenAnalytics()
{
    lcd.setCursor(0,0);
    lcd.print("Avg:");
    lcd.print(averageVoltage,2);
    lcd.print("V");

    lcd.setCursor(0,1);
    lcd.print("Imb:");
    lcd.print(imbalance,1);
    lcd.print("%");
}

void screenCells()
{
    lcd.setCursor(0,0);
    lcd.print("Strong:C");
    lcd.print(strongestCell);

    lcd.setCursor(0,1);
    lcd.print("Weak:C");
    lcd.print(weakestCell);
}

void screenProtection()
{
    lcd.setCursor(0,0);

    lcd.print("Relay:");

    if(relayState)
        lcd.print("ON ");
    else
        lcd.print("OFF");

    lcd.setCursor(0,1);

    switch(mode)
    {
        case NORMAL:
            lcd.print("NORMAL");
            break;

        case DEGRADED:
            lcd.print("DEGRADE");
            break;

        case FAILSAFE:
            lcd.print("FAILSAFE");
            break;

        case SHUTDOWN:
            lcd.print("SHUTDOWN");
            break;
    }
}

void screenDiagnostic()
{
    lcd.setCursor(0,0);
    lcd.print("Fault:");
    lcd.print(faultMessage);

    lcd.setCursor(0,1);
    lcd.print("Logs:");
    lcd.print(logIndex);
}

void screenRuntime()
{
    lcd.setCursor(0,0);
    lcd.print("Runtime");

    lcd.setCursor(0,1);
    lcd.print("Mode:");

    switch(mode)
    {
        case NORMAL:
            lcd.print("NORM");
            break;

        case DEGRADED:
            lcd.print("DEGR");
            break;

        case FAILSAFE:
            lcd.print("SAFE");
            break;

        case SHUTDOWN:
            lcd.print("STOP");
            break;
    }
}

//====================== LCD MANAGER ======================

void updateLCD()
{
    lcd.clear();

    if(mode==FAILSAFE || mode==SHUTDOWN)
    {
        lcd.setCursor(0,0);
        lcd.print("!! WARNING !!");

        lcd.setCursor(0,1);
        lcd.print(faultMessage);

        return;
    }

    switch(screen)
    {
        case 0:
            screenVoltage();
            break;

        case 1:
            screenAnalytics();
            break;

        case 2:
            screenCells();
            break;

        case 3:
            screenProtection();
            break;

        case 4:
            screenDiagnostic();
            break;

        case 5:
            screenRuntime();
            break;
    }
}

//====================== SERIAL MONITOR ======================

void displaySerial()
{
    Serial.println("\n==============================");

    for(int i=0;i<4;i++)
    {
        Serial.print("Cell ");
        Serial.print(i+1);
        Serial.print(" : ");
        Serial.print(cell[i],2);
        Serial.println(" V");
    }

    Serial.print("Average Voltage : ");
    Serial.println(averageVoltage,2);

    Serial.print("Highest Cell : ");
    Serial.println(highestVoltage,2);

    Serial.print("Lowest Cell : ");
    Serial.println(lowestVoltage,2);

    Serial.print("Imbalance : ");
    Serial.print(imbalance,2);
    Serial.println("%");

    Serial.print("Relay : ");
    Serial.println(relayState ? "ON" : "OFF");

    Serial.print("WiFi : ");

    if(wifiConnected)
    {
        Serial.print("Connected (");
        Serial.print(WiFi.RSSI());
        Serial.println(" dBm)");
    }
    else
    {
        Serial.println("Disconnected");
    }

    Serial.print("Mode : ");

    switch(mode)
    {
        case NORMAL:
            Serial.println("NORMAL");
            break;

        case DEGRADED:
            Serial.println("DEGRADED");
            break;

        case FAILSAFE:
            Serial.println("FAILSAFE");
            break;

        case SHUTDOWN:
            Serial.println("SHUTDOWN");
            break;
    }

    Serial.print("Fault : ");
    Serial.println(faultMessage);

    Serial.print("Recommendation : ");
    Serial.println(recommendation);

    Serial.print("Risk Level : ");
    Serial.println(riskLevel);

    Serial.print("Fault Counter : ");
    Serial.println(faultCounter);

    Serial.print("Queue Size : ");
    Serial.println(queueRear);

    Serial.println("==============================");
}
//====================== SETUP ======================

void setup()
{
    Serial.begin(115200);

    lcd.init();
    lcd.backlight();

    pinMode(relayPin, OUTPUT);
    pinMode(buzzerPin, OUTPUT);

    pinMode(redLED, OUTPUT);
    pinMode(yellowLED, OUTPUT);
    pinMode(greenLED, OUTPUT);

    digitalWrite(relayPin, HIGH);

    // Connect WiFi
    WiFi.begin(ssid, pass);

    // Configure Blynk
    Blynk.config(BLYNK_AUTH_TOKEN);

    Serial.println("=================================");
    Serial.println("Executive Battery Intelligence Dashboard");
    Serial.println("Task 6 Started...");
    Serial.println("=================================");
}

//====================== LOOP ======================

void loop()
{
    checkWiFi();

    if(wifiConnected)
    {
        Blynk.run();
    }

    unsigned long now = millis();

    //================ Sensor Update =================

    if(now - sensorTimer >= 500)
    {
        sensorTimer = now;

        readCells();

        calculateBattery();

        runtimeManager();

        updateRelay();

        updateLEDs();

        updateRecommendation();

        sendTelemetry();

        displaySerial();
    }

    //================ LCD Screen Rotation =================

    if(mode == NORMAL && now - screenTimer >= 2000)
    {
        screenTimer = now;

        screen++;

        if(screen > 5)
            screen = 0;
    }

    //================ LCD Refresh =================

    if(now - lcdTimer >= 300)
    {
        lcdTimer = now;

        updateLCD();
    }

    //================ WiFi Service =================

    if(now - wifiTimer >= 5000)
    {
        wifiTimer = now;

        if(!wifiConnected)
        {
            reconnectWiFi();
        }
        else
        {
            syncEvents();

            sendRSSI();

            // Executive Dashboard Widgets

            Blynk.virtualWrite(V9, queueRear);

            Blynk.virtualWrite(V10, WiFi.RSSI());

            Blynk.virtualWrite(V12, recommendation);

            Blynk.virtualWrite(V13, riskLevel);

            Blynk.virtualWrite(V14, faultCounter);
        }
    }

    //================ Buzzer =================

    updateBuzzer();
}