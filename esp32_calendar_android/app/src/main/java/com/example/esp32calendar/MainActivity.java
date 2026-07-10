package com.example.esp32calendar;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelUuid;
import android.text.InputFilter;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.widget.*;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.*;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Calendar;
import java.util.Locale;
import java.util.UUID;

public class MainActivity extends Activity {
    private static final String DEVICE_NAME = "ESP32S3-Hardware";
    private static final String DEFAULT_BASE_URL = "http://192.168.4.1";
    private static final UUID BLE_SERVICE_UUID = uuid16(0x00FF);
    private static final UUID 











BLE_STATUS_UUID = uuid16(0xFF01);
    private static final UUID BLE_COMMAND_UUID = uuid16(0xFF02);
    private static final String[] WEEKDAYS = {"\u5468\u65e5", "\u5468\u4e00", "\u5468\u4e8c", "\u5468\u4e09", "\u5468\u56db", "\u5468\u4e94", "\u5468\u516d"};

    private final int bg = Color.rgb(13, 17, 22);
    private final int panel = Color.rgb(18, 25, 34);
    private final int line = Color.rgb(36, 49, 61);
    private final int field = Color.rgb(12, 18, 24);
    private final int text = Color.rgb(232, 238, 243);
    private final int muted = Color.rgb(143, 161, 178);
    private final int green = Color.rgb(32, 201, 151);
    private final int amber = Color.rgb(255, 176, 32);













    private EditText baseUrlEdit, yearEdit, monthEdit, dayEdit, hourEdit, minuteEdit, secondEdit, alarmHourEdit, alarmMinuteEdit, eventContentEdit, eventYearEdit, eventMonthEdit, eventDayEdit, eventHourEdit, eventMinuteEdit;
    private Spinner weekdaySpinner;
    private RadioGroup timeModeGroup, alarmModeGroup;
    private RadioButton time24Button, alarm24Button;
    private Switch alarmSwitch;
    private TextView linkBadge, statusValue, alarmValue, logView;

    private BluetoothAdapter bluetoothAdapter;
 








   private BluetoothLeScanner bleScanner;
    private BluetoothGatt bluetoothGatt;
    private BluetoothGattCharacteristic statusCharacteristic, commandCharacteristic;
    private boolean useBle;
    private final Handler handler = new Handler(Looper.getMainLooper());

    @Override
    protected void onCreate(Bundle savedInstanceState) {
 






       super.onCreate(savedInstanceState);
        BluetoothManager manager = (BluetoothManager) getSystemService(Context.BLUETOOTH_SERVICE);
        bluetoothAdapter = manager != null ? manager.getAdapter() : null;
        bleScanner = bluetoothAdapter != null ? bluetoothAdapter.getBluetoothLeScanner() : null;
        setContentView(createContent());




        requestBlePermissions();
        fillFromPhoneTime();
        refreshStatus();
    }






    private View createContent() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
 



       scroll.setBackgroundColor(bg);
        LinearLayout root = vertical();
        root.setPadding(dp(18), dp(18), dp(18), dp(24));
        scroll.addView(root);





        LinearLayout header = horizontal();
        header.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout titleBox = vertical();
 



       header.addView(titleBox, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        titleBox.addView(label("ESP32-S3 \u4e07\u5e74\u5386", 25, text, true));
        titleBox.addView(label("\u65f6\u95f4\u3001\u661f\u671f\u3001\u95f9\u949f\u8bbe\u7f6e", 13, muted, false));
 


       linkBadge = badge("WiFi");
        header.addView(linkBadge);
        root.addView(header, matchWrap());




        root.addView(connectionPanel());
        root.addView(statusPanel());
 


       root.addView(timePanel());
        root.addView(alarmPanel());
        root.addView(eventPanel());
        root.addView(logPanel());
 


       return scroll;
    }

 


   private View connectionPanel() {
        LinearLayout box = card();
        box.addView(fieldLabel("\u8bbe\u5907\u5730\u5740"));
        baseUrlEdit = edit(DEFAULT_BASE_URL, InputType.TYPE_TEXT_VARIATION_URI, 0);
        box.addView(baseUrlEdit, matchHeightNoMargin(44));
 


       LinearLayout buttons = buttonRow();
        buttons.addView(button("\u5237\u65b0\u72b6\u6001", v -> refreshStatus()), weighted());
 

       buttons.addView(button("\u8fde\u63a5 BLE", v -> startBleScan()), weighted());
        box.addView(buttons);
 

       return box;
    }

 


   private View statusPanel() {
        LinearLayout box = card();
 

       statusValue = label("--", 15, text, false);
        alarmValue = label("--", 15, text, false);
 

       box.addView(row("\u5f53\u524d\u65f6\u95f4", statusValue));
        box.addView(row("\u95f9\u949f", alarmValue));
 

       return box;
    }



    private View timePanel() {
 

       LinearLayout box = card();
        box.addView(label("\u8bbe\u7f6e\u65e5\u671f\u548c\u65f6\u95f4", 16, text, true));
 

       LinearLayout date = horizontalInputs();
        yearEdit = edit("", InputType.TYPE_CLASS_NUMBER, 4);
 

       monthEdit = edit("", InputType.TYPE_CLASS_NUMBER, 2);
    
    dayEdit = edit("", InputType.TYPE_CLASS_NUMBER, 2);
        date.addView(inputBlock("\u5e74", yearEdit), weighted());
 

       date.addView(inputBlock("\u6708", monthEdit), weighted());
        date.addView(inputBlock("\u65e5", dayEdit), weighted());
 

       box.addView(date);

 

       LinearLayout time = horizontalInputs();
        hourEdit = edit("", InputType.TYPE_CLASS_NUMBER, 2);
 

       minuteEdit = edit("", InputType.TYPE_CLASS_NUMBER, 2);
        secondEdit = edit("", InputType.TYPE_CLASS_NUMBER, 2);
 

       time.addView(inputBlock("\u65f6", hourEdit), weighted());
        time.addView(inputBlock("\u5206", minuteEdit), weighted());

 
       time.addView(inputBlock("\u79d2", secondEdit), weighted());
 
       box.addView(time);


        LinearLayout opts = horizontalInputs();
 

       weekdaySpinner = new Spinner(this);
 
       ArrayAdapter<String> adapter = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, WEEKDAYS);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        weekdaySpinner.setAdapter(adapter);
 

       opts.addView(inputBlock("\u661f\u671f", weekdaySpinner), weighted());
 
       box.addView(opts);

       timeModeGroup = modeGroup();
 
       time24Button = addMode(timeModeGroup, "24H");
 
       addMode(timeModeGroup, "AM");
 
       addMode(timeModeGroup, "PM");
 
       time24Button.setChecked(true);
 
       box.addView(inputBlock("\u65f6\u5236", timeModeGroup), matchWrap());


 
       LinearLayout buttons = buttonRow();
 
       buttons.addView(button("\u4f7f\u7528\u624b\u673a\u65f6\u95f4", v -> fillFromPhoneTime()), weighted());
 
       buttons.addView(button("\u5199\u5165\u8bbe\u5907", v -> syncFormTime()), weighted());
 
       box.addView(buttons);
 
       return box;
 
   }


 
   private View alarmPanel() {
 
       LinearLayout box = card();
 
       box.addView(label("\u95f9\u949f\u8bbe\u7f6e", 16, text, true));
 
       LinearLayout time = horizontalInputs();
 
       alarmHourEdit = edit("07", InputType.TYPE_CLASS_NUMBER, 2);
 
       alarmMinuteEdit = edit("30", InputType.TYPE_CLASS_NUMBER, 2);
 
       time.addView(inputBlock("\u65f6", alarmHourEdit), weighted());
 
       time.addView(inputBlock("\u5206", alarmMinuteEdit), weighted());
 
       box.addView(time);


 
       LinearLayout opts = horizontalInputs();
 
       alarmModeGroup = modeGroup();
 
       alarm24Button = addMode(alarmModeGroup, "24H");
 
       addMode(alarmModeGroup, "AM");
 
       addMode(alarmModeGroup, "PM");
 
       alarm24Button.setChecked(true);
 
       box.addView(inputBlock("\u65f6\u5236", alarmModeGroup), matchWrap());
 
       alarmSwitch = new Switch(this);
 
       alarmSwitch.setText("\u542f\u7528");
 
       alarmSwitch.setTextColor(text);
 
       opts.addView(inputBlock("\u5f00\u5173", alarmSwitch), weighted());
 
       box.addView(opts);
 
       box.addView(button("\u4fdd\u5b58\u95f9\u949f", v -> syncAlarm()), matchHeight(44));
 
       return box;
 
   }


 

   private View eventPanel() {
       LinearLayout box = card();
       box.addView(label("\u4e8b\u4ef6\u63d0\u9192", 16, text, true));
       eventContentEdit = edit("", InputType.TYPE_CLASS_TEXT, 30);
       eventContentEdit.setHint("\u4e8b\u4ef6\u5185\u5bb9");
       box.addView(inputBlock("\u5185\u5bb9", eventContentEdit), matchWrap());

       LinearLayout date = horizontalInputs();
       eventYearEdit = edit("", InputType.TYPE_CLASS_NUMBER, 4);
       eventMonthEdit = edit("", InputType.TYPE_CLASS_NUMBER, 2);
       eventDayEdit = edit("", InputType.TYPE_CLASS_NUMBER, 2);
       date.addView(inputBlock("\u5e74", eventYearEdit), weighted());
       date.addView(inputBlock("\u6708", eventMonthEdit), weighted());
       date.addView(inputBlock("\u65e5", eventDayEdit), weighted());
       box.addView(date);

       LinearLayout time = horizontalInputs();
       eventHourEdit = edit("09", InputType.TYPE_CLASS_NUMBER, 2);
       eventMinuteEdit = edit("00", InputType.TYPE_CLASS_NUMBER, 2);
       time.addView(inputBlock("\u65f6", eventHourEdit), weighted());
       time.addView(inputBlock("\u5206", eventMinuteEdit), weighted());
       box.addView(time);

       LinearLayout buttons = buttonRow();
       buttons.addView(button("\u586b\u5165\u660e\u5929", v -> fillEventTomorrow()), weighted());
       buttons.addView(button("\u53d1\u9001\u4e8b\u4ef6", v -> syncEvent()), weighted());
       box.addView(buttons);
       fillEventTomorrow();
       return box;
   }

   private void fillEventTomorrow() {
       Calendar next = Calendar.getInstance();
       next.add(Calendar.DAY_OF_MONTH, 1);
       setText(eventYearEdit, next.get(Calendar.YEAR), false);
       setText(eventMonthEdit, next.get(Calendar.MONTH) + 1, true);
       setText(eventDayEdit, next.get(Calendar.DAY_OF_MONTH), true);
   }

   private void syncEvent() {
       try {
           String content = eventContentEdit.getText().toString().trim();
           if (content.isEmpty()) throw new IllegalArgumentException("\u4e8b\u4ef6\u5185\u5bb9\u4e0d\u80fd\u4e3a\u7a7a");
           JSONObject body = new JSONObject();
           body.put("content", content);
           body.put("year", readInt(eventYearEdit, 2000, 2099, "\u4e8b\u4ef6\u5e74"));
           body.put("month", readInt(eventMonthEdit, 1, 12, "\u4e8b\u4ef6\u6708"));
           body.put("day", readInt(eventDayEdit, 1, 31, "\u4e8b\u4ef6\u65e5"));
           body.put("hour", readInt(eventHourEdit, 0, 23, "\u4e8b\u4ef6\u65f6"));
           body.put("minute", readInt(eventMinuteEdit, 0, 59, "\u4e8b\u4ef6\u5206"));
           sendCommand("add_event", body, "/api/events");
       } catch (Exception e) {
           log("ERROR " + e.getMessage());
           toast(e.getMessage());
       }
   }

   private View logPanel() {
 
       LinearLayout box = card();
 
       box.addView(label("\u901a\u4fe1\u65e5\u5fd7", 16, text, true));
 
       logView = label("", 12, muted, false);
 
       logView.setTypeface(Typeface.MONOSPACE);
 
       logView.setPadding(0, dp(8), 0, 0);
 
       box.addView(logView);
 
       return box;
 
   }


 
   private void fillFromPhoneTime() {
 
       Calendar now = Calendar.getInstance();
 
       setText(yearEdit, now.get(Calendar.YEAR), false);
 
       setText(monthEdit, now.get(Calendar.MONTH) + 1, true);
 
       setText(dayEdit, now.get(Calendar.DAY_OF_MONTH), true);
 
       setText(hourEdit, now.get(Calendar.HOUR_OF_DAY), true);
 
       setText(minuteEdit, now.get(Calendar.MINUTE), true);
 
       setText(secondEdit, now.get(Calendar.SECOND), true);
 
       weekdaySpinner.setSelection(now.get(Calendar.DAY_OF_WEEK) - 1);
 
       time24Button.setChecked(true);
 
   }


 
   private void refreshStatus() {
 
       if (useBle && statusCharacteristic != null && bluetoothGatt != null) {
 
           log("BLE read status");
 
           bluetoothGatt.readCharacteristic(statusCharacteristic);
 
           return;
 
       }
 
       new Thread(() -> {
 
           try {
 
               String json = http("GET", "/api/status", null);
 
               runOnUiThread(() -> applyStatus(json));
 
           } catch (Exception e) {
 
               runOnUiThread(() -> { setBadge("Offline", amber); log("ERROR " + e.getMessage()); });
 
           }
 
       }).start();
 
   }


 
   private void syncFormTime() {
 
       try {
 
           JSONObject body = new JSONObject();
 
           body.put("year", readInt(yearEdit, 2000, 2099, "\u5e74"));
 
           body.put("month", readInt(monthEdit, 1, 12, "\u6708"));
 
           body.put("day", readInt(dayEdit, 1, 31, "\u65e5"));
 
           body.put("hour", readHour(hourEdit, selectedMode(timeModeGroup)));
 
           body.put("minute", readInt(minuteEdit, 0, 59, "\u5206"));
 
           body.put("second", readInt(secondEdit, 0, 59, "\u79d2"));
 
           body.put("weekday", weekdaySpinner.getSelectedItemPosition());
 
           body.put("use_24h", time24Button.isChecked());
 
           sendCommand("set_time", body, "/api/time");
 
       } catch (Exception e) {
 
           log("ERROR " + e.getMessage());
 
           toast(e.getMessage());
 
       }
 
   }


 
   private void syncAlarm() {
 
       try {
 
           JSONObject body = new JSONObject();
 
           body.put("enabled", alarmSwitch.isChecked());
 
           body.put("hour", readHour(alarmHourEdit, selectedMode(alarmModeGroup)));
 
           body.put("minute", readInt(alarmMinuteEdit, 0, 59, "\u95f9\u949f\u5206"));
 
           sendCommand("set_alarm", body, "/api/alarm");
 
       } catch (Exception e) {
 
           log("ERROR " + e.getMessage());
 
           toast(e.getMessage());
 
       }
 
   }


 
   private void sendCommand(String cmd, JSONObject body, String httpPath) throws JSONException {
 
       if (useBle && commandCharacteristic != null && bluetoothGatt != null) {
 
           body.put("cmd", cmd);
 
           commandCharacteristic.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
 
           commandCharacteristic.setValue(body.toString().getBytes(StandardCharsets.UTF_8));
 
           boolean queued = bluetoothGatt.writeCharacteristic(commandCharacteristic);
 
           log((queued ? "BLE write queued " : "BLE write failed to queue ") + body);
 
           if (!queued) setBadge("Write fail", amber);
 
           return;
 
       }
 
       new Thread(() -> {
 
           try {
 
               String response = http("POST", httpPath, body.toString());
 
               runOnUiThread(() -> { log("OK " + response); refreshStatus(); });
 
           } catch (Exception e) {
 
               runOnUiThread(() -> log("ERROR " + e.getMessage()));
 
           }
 
       }).start();
 
   }


 
   private String http(String method, String path, String body) throws IOException {
 
       URL url = new URL(baseUrlEdit.getText().toString().trim() + path);
 
       HttpURLConnection conn = (HttpURLConnection) url.openConnection();
 
       conn.setConnectTimeout(3000);
 
       conn.setReadTimeout(3000);
 
       conn.setRequestMethod(method);
 
       conn.setRequestProperty("Accept", "application/json");
 
       if (body != null) {
 
           conn.setDoOutput(true);
 
           conn.setRequestProperty("Content-Type", "application/json; charset=utf-8");
 
           BufferedWriter writer = new BufferedWriter(new OutputStreamWriter(conn.getOutputStream(), StandardCharsets.UTF_8));
 
           writer.write(body);
 
           writer.close();
 
       }
 
       BufferedReader reader = new BufferedReader(new InputStreamReader(conn.getInputStream(), StandardCharsets.UTF_8));
 
       StringBuilder sb = new StringBuilder();
 
       String lineText;
 
       while ((lineText = reader.readLine()) != null) sb.append(lineText);
 
       reader.close();
 
       return sb.toString();
 
   }


 
   private void applyStatus(String json) {
 
       try {
 
           JSONObject root = new JSONObject(json);
           JSONObject time = root.optJSONObject("time");
           boolean use24h = true;
           if (time != null) {
               int hour = time.optInt("hour");
               use24h = time.optBoolean("use_24h", true);
               statusValue.setText(String.format(Locale.US, "%04d-%02d-%02d %02d:%02d:%02d %s",
                       time.optInt("year"), time.optInt("month"), time.optInt("day"),
                       hour, time.optInt("minute"), time.optInt("second"),
                       use24h ? "24H" : (hour < 12 ? "AM" : "PM")));
               setText(yearEdit, time.optInt("year"), false);
               setText(monthEdit, time.optInt("month"), true);
               setText(dayEdit, time.optInt("day"), true);
               setModeAndHour(timeModeGroup, hourEdit, hour, use24h);
               setText(minuteEdit, time.optInt("minute"), true);
               setText(secondEdit, time.optInt("second"), true);
           }

           JSONObject alarm = root.optJSONObject("alarm");
           if (alarm != null) {
               int hour = alarm.optInt("hour", 7);
               int minute = alarm.optInt("minute", 30);
               boolean enabled = alarm.optBoolean("enabled", false);
               alarmSwitch.setChecked(enabled);
               setModeAndHour(alarmModeGroup, alarmHourEdit, hour, use24h);
               setText(alarmMinuteEdit, minute, true);
               alarmValue.setText((enabled ? "\u5df2\u542f\u7528 " : "\u672a\u542f\u7528 ") + String.format(Locale.US, "%02d:%02d", hour, minute));
           }

           setBadge(useBle ? "BLE" : "WiFi", green);
 
           log("STATUS " + new SimpleDateFormat("HH:mm:ss", Locale.US).format(Calendar.getInstance().getTime()));
 
       } catch (JSONException e) {
 
           log("ERROR parse status: " + e.getMessage());
 
       }
 
   }


 
   private void startBleScan() {
 
       if (bluetoothAdapter == null || bleScanner == null) { toast("\u5f53\u524d\u624b\u673a\u4e0d\u652f\u6301 BLE"); return; }
 
       if (Build.VERSION.SDK_INT >= 31 && (checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) != PackageManager.PERMISSION_GRANTED || checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED)) { requestBlePermissions(); return; }
 
       log("BLE scanning " + DEVICE_NAME);
 
       setBadge("Scanning", amber);
 
       ScanSettings settings = new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
       bleScanner.startScan(null, settings, scanCallback);
       handler.postDelayed(() -> {
           if (!useBle) {
               try { bleScanner.stopScan(scanCallback); } catch (Exception ignored) {}
               setBadge("Not found", amber);
               log("BLE scan timeout");
           }
       }, 10000);
 
   }


 
   private final ScanCallback scanCallback = new ScanCallback() {
 
       @Override public void onScanResult(int callbackType, ScanResult result) {
 
           BluetoothDevice device = result.getDevice();
 
           if (device == null) return;
 
           if (Build.VERSION.SDK_INT >= 31 && checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) return;
 
           String name = device.getName();
           ScanRecord record = result.getScanRecord();
           if ((name == null || name.isEmpty()) && record != null) name = record.getDeviceName();
           boolean target = DEVICE_NAME.equals(name) || hasTargetService(record);
           if (name != null && !name.isEmpty()) {
               String seenName = name;
               runOnUiThread(() -> log("BLE seen " + seenName + " " + device.getAddress()));
           }
 
           if (target) {
 
               bleScanner.stopScan(this);
 
               String foundName = name != null ? name : "service 0x00FF";
               runOnUiThread(() -> log("BLE found " + foundName + " " + device.getAddress()));
 
               runOnUiThread(() -> setBadge("Connecting", amber));
 
               bluetoothGatt = device.connectGatt(MainActivity.this, false, gattCallback);
 
           }
 
       }
 
   };


 

   private boolean hasTargetService(ScanRecord record) {
       if (record == null || record.getServiceUuids() == null) return false;
       for (ParcelUuid uuid : record.getServiceUuids()) {
           if (BLE_SERVICE_UUID.equals(uuid.getUuid())) return true;
       }
       return false;
   }
   private final BluetoothGattCallback gattCallback = new BluetoothGattCallback() {
 
       @Override public void onConnectionStateChange(BluetoothGatt gatt, int status, int newState) {
 
           runOnUiThread(() -> log("BLE connection state=" + newState + " status=" + status));
 
           if (newState == BluetoothProfile.STATE_CONNECTED) {
 
               useBle = true;
 
               runOnUiThread(() -> setBadge("BLE", green));
 
               gatt.requestMtu(247);
               gatt.discoverServices();
 
           } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
 
               useBle = false;
 
               runOnUiThread(() -> setBadge("Offline", amber));
 
           }
 
       }
 
       @Override public void onMtuChanged(BluetoothGatt gatt, int mtu, int status) {
 
           runOnUiThread(() -> log("BLE MTU=" + mtu + " status=" + status));
 
       }
 
       @Override public void onServicesDiscovered(BluetoothGatt gatt, int status) {
 
           runOnUiThread(() -> log("BLE services status=" + status));
 
           BluetoothGattService service = gatt.getService(BLE_SERVICE_UUID);
 
           if (service != null) {
 
               statusCharacteristic = service.getCharacteristic(BLE_STATUS_UUID);
 
               commandCharacteristic = service.getCharacteristic(BLE_COMMAND_UUID);
 
               runOnUiThread(() -> { log("BLE service ready"); refreshStatus(); });
 
           } else {
 
               runOnUiThread(() -> { setBadge("No service", amber); log("BLE service 0x00FF not found"); });
 
           }
 
       }
 
       @Override public void onCharacteristicRead(BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, int status) {
 
           if (BLE_STATUS_UUID.equals(characteristic.getUuid())) {
 
               String json = new String(characteristic.getValue(), StandardCharsets.UTF_8);
 
               runOnUiThread(() -> applyStatus(json));
 
           }
 
       }
 
       @Override public void onCharacteristicWrite(BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, int status) {
 
           runOnUiThread(() -> {
               log("BLE write status=" + status);
               if (status == BluetoothGatt.GATT_SUCCESS) {
                   handler.postDelayed(() -> refreshStatus(), 1500);
               } else {
                   setBadge("Write err", amber);
               }
           });
 
       }
 
   };


 
   private void requestBlePermissions() {
 
       if (Build.VERSION.SDK_INT >= 31) requestPermissions(new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT, Manifest.permission.ACCESS_FINE_LOCATION}, 7);
 
       else if (Build.VERSION.SDK_INT >= 23) requestPermissions(new String[]{Manifest.permission.ACCESS_FINE_LOCATION}, 7);
 
   }


 
   private void setModeAndHour(RadioGroup group, EditText edit, int hour24, boolean use24h) {
       String mode = "24H";
       int displayHour = hour24;
       if (!use24h) {
           mode = hour24 < 12 ? "AM" : "PM";
           displayHour = hour24 % 12;
           if (displayHour == 0) displayHour = 12;
       }
       for (int i = 0; i < group.getChildCount(); i++) {
           View child = group.getChildAt(i);
           if (child instanceof RadioButton && mode.equals(((RadioButton) child).getText().toString())) {
               ((RadioButton) child).setChecked(true);
               break;
           }
       }
       setText(edit, displayHour, true);
   }

   private int selectedMode(RadioGroup group) {
 
       RadioButton checked = findViewById(group.getCheckedRadioButtonId());
 
       if (checked == null) return 24;
 
       String value = checked.getText().toString();
 
       if ("AM".equals(value)) return 0;
 
       if ("PM".equals(value)) return 12;
 
       return 24;
 
   }


 
   private int readHour(EditText view, int mode) {
 
       if (mode == 24) return readInt(view, 0, 23, "\u65f6");
 
       int hour = readInt(view, 1, 12, "\u65f6");
 
       return (hour % 12) + mode;
 
   }


 
   private int readInt(EditText view, int min, int max, String name) {
 
       String raw = view.getText().toString().trim();
 
       if (raw.isEmpty()) throw new IllegalArgumentException(name + "\u4e0d\u80fd\u4e3a\u7a7a");
 
       int value = Integer.parseInt(raw);
 
       if (value < min || value > max) throw new IllegalArgumentException(name + "\u8303\u56f4\u5e94\u4e3a " + min + "-" + max);
 
       return value;
 
   }


 
   private static UUID uuid16(int value) { return UUID.fromString(String.format(Locale.US, "0000%04x-0000-1000-8000-00805f9b34fb", value)); }
 
   private LinearLayout vertical() { LinearLayout v = new LinearLayout(this); v.setOrientation(LinearLayout.VERTICAL); return v; }
 
   private LinearLayout horizontal() { LinearLayout h = new LinearLayout(this); h.setOrientation(LinearLayout.HORIZONTAL); return h; }
 
   private LinearLayout horizontalInputs() { LinearLayout h = horizontal(); h.setPadding(0, dp(10), 0, 0); return h; }
 
   private LinearLayout card() { LinearLayout b = vertical(); b.setPadding(dp(14), dp(12), dp(14), dp(14)); b.setBackground(new RoundedBg(panel, line, dp(8))); LinearLayout.LayoutParams lp = matchWrap(); lp.setMargins(0, dp(14), 0, 0); b.setLayoutParams(lp); return b; }
 
   private LinearLayout inputBlock(String title, View input) { LinearLayout b = vertical(); b.addView(fieldLabel(title)); b.addView(input, matchHeightNoMargin(44)); return b; }
 
   private LinearLayout buttonRow() { LinearLayout b = horizontal(); b.setPadding(0, dp(12), 0, 0); return b; }
 
   private EditText edit(String value, int inputType, int maxLen) { EditText e = new EditText(this); e.setText(value); e.setSingleLine(true); e.setInputType(inputType); e.setTextColor(text); e.setHintTextColor(muted); e.setTextSize(15); e.setGravity(Gravity.CENTER); e.setPadding(dp(8), 0, dp(8), 0); e.setBackground(new RoundedBg(field, line, dp(6))); if (maxLen > 0) e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(maxLen)}); return e; }
 
   private RadioGroup modeGroup() { RadioGroup g = new RadioGroup(this); g.setOrientation(RadioGroup.HORIZONTAL); g.setGravity(Gravity.CENTER); return g; }
 
   private RadioButton addMode(RadioGroup group, String value) { RadioButton b = new RadioButton(this); b.setText(value); b.setTextColor(text); b.setTextSize(13); b.setSingleLine(true); b.setGravity(Gravity.CENTER); b.setPadding(0, 0, 0, 0); group.addView(b, new RadioGroup.LayoutParams(0, RadioGroup.LayoutParams.WRAP_CONTENT, 1)); return b; }
 
   private TextView label(String s, int sp, int color, boolean bold) { TextView v = new TextView(this); v.setText(s); v.setTextColor(color); v.setTextSize(sp); if (bold) v.setTypeface(Typeface.DEFAULT, Typeface.BOLD); return v; }
 
   private TextView fieldLabel(String s) { TextView v = label(s, 12, muted, true); v.setPadding(0, 0, 0, dp(6)); return v; }
 
   private TextView badge(String s) { TextView v = label(s, 13, green, true); v.setGravity(Gravity.CENTER); v.setPadding(dp(14), 0, dp(14), 0); v.setMinHeight(dp(30)); v.setBackground(new RoundedBg(Color.rgb(17, 42, 36), green, dp(15))); return v; }
 
   private void setBadge(String value, int color) { linkBadge.setText(value); linkBadge.setTextColor(color); linkBadge.setBackground(new RoundedBg(color == green ? Color.rgb(17, 42, 36) : Color.rgb(47, 34, 16), color, dp(15))); }
 
   private Button button(String value, View.OnClickListener listener) { Button b = new Button(this); b.setText(value); b.setTextColor(Color.WHITE); b.setTextSize(13); b.setAllCaps(false); b.setBackground(new RoundedBg(Color.rgb(31, 143, 120), Color.TRANSPARENT, dp(6))); b.setOnClickListener(listener); return b; }
 
   private View row(String title, TextView value) { LinearLayout r = horizontal(); r.setGravity(Gravity.CENTER_VERTICAL); r.setPadding(0, dp(6), 0, dp(6)); r.addView(label(title, 13, muted, true), new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1)); r.addView(value); return r; }
 
   private void log(String s) { if (logView == null) return; String old = logView.getText().toString(); String next = "[" + new SimpleDateFormat("HH:mm:ss", Locale.US).format(Calendar.getInstance().getTime()) + "] " + s; logView.setText(next + (old.isEmpty() ? "" : "\n" + old)); }
 
   private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_SHORT).show(); }
 
   private void setText(EditText edit, int value, boolean twoDigits) { if (edit != null) edit.setText(twoDigits ? String.format(Locale.US, "%02d", value) : String.valueOf(value)); }
 
   private LinearLayout.LayoutParams matchWrap() { return new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT); }
 
   private LinearLayout.LayoutParams matchHeight(int h) { LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(h)); lp.setMargins(0, dp(12), 0, 0); return lp; }
 
   private LinearLayout.LayoutParams matchHeightNoMargin(int h) { return new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(h)); }
 
   private LinearLayout.LayoutParams weighted() { LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1); lp.setMargins(0, 0, dp(8), 0); return lp; }
 
   private int dp(int value) { return (int)(value * getResources().getDisplayMetrics().density + 0.5f); }
}



