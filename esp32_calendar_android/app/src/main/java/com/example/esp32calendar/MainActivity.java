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
import org.json.JSONArray;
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
    private static final int ALARM_COUNT = 5;
    private static final int TRACK_COUNT = 15;
    private static final String[] TRACK_LABELS = buildTrackLabels();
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
    private final EditText[] alarmHourEdits = new EditText[ALARM_COUNT];
    private final EditText[] alarmMinuteEdits = new EditText[ALARM_COUNT];
    private final Switch[] alarmSwitches = new Switch[ALARM_COUNT];
    private final Spinner[] alarmTrackSpinners = new Spinner[ALARM_COUNT];
    private final RadioGroup[] alarmModeGroups = new RadioGroup[ALARM_COUNT];
    private Spinner weekdaySpinner;
    private RadioGroup timeModeGroup, alarmModeGroup;
    private RadioButton time24Button, alarm24Button;
    private Switch alarmSwitch;
    private TextView linkBadge, statusValue, alarmValue, logView, tempValue, humidityValue, lockStateValue;
    private Button unlockButton;
    private boolean lastUse24h = true;
    private boolean lastMagnetPresent = false;
    private boolean lastUnlocked = false;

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
 


       root.addView(envPanel());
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



    private View envPanel() {
        LinearLayout box = card();
        box.addView(label("\u73af\u5883\u76d1\u6d4b", 16, text, true));

        LinearLayout gauges = horizontal();
        gauges.setPadding(0, dp(12), 0, 0);

        LinearLayout tempBox = vertical();
        tempBox.setPadding(dp(12), dp(10), dp(12), dp(12));
        tempBox.setBackground(new RoundedBg(field, line, dp(10)));
        tempBox.addView(label("\u6e29\u5ea6 (\u2103)", 12, muted, true));
        tempValue = label("--", 34, green, true);
        tempValue.setGravity(Gravity.CENTER);
        tempBox.addView(tempValue, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        LinearLayout humidBox = vertical();
        humidBox.setPadding(dp(12), dp(10), dp(12), dp(12));
        humidBox.setBackground(new RoundedBg(field, line, dp(10)));
        humidBox.addView(label("\u6e7f\u5ea6 (%)", 12, muted, true));
        humidityValue = label("--", 34, Color.rgb(64, 156, 255), true);
        humidityValue.setGravity(Gravity.CENTER);
        humidBox.addView(humidityValue, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        gauges.addView(tempBox, weighted());
        gauges.addView(humidBox, weighted());
        box.addView(gauges);

        LinearLayout lockRow = horizontal();
        lockRow.setGravity(Gravity.CENTER_VERTICAL);
        lockRow.setPadding(0, dp(12), 0, 0);
        lockRow.addView(label("\u9501\u5b9a\u72b6\u6001", 13, muted, true), new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        lockStateValue = label("--", 14, muted, true);
        lockRow.addView(lockStateValue);
        unlockButton = button("\u89e3\u9501", v -> promptUnlock());
        LinearLayout.LayoutParams ulp = new LinearLayout.LayoutParams(dp(72), dp(40));
        ulp.setMargins(dp(8), 0, 0, 0);
        lockRow.addView(unlockButton, ulp);
        box.addView(lockRow);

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

       for (int i = 0; i < ALARM_COUNT; i++) {
           final int index = i;
           LinearLayout block = vertical();
           block.setPadding(0, dp(12), 0, 0);

           LinearLayout row = horizontal();
           row.setGravity(Gravity.CENTER_VERTICAL);

           TextView title = label(String.format(Locale.US, "#%d", i + 1), 14, muted, true);
           title.setGravity(Gravity.CENTER);
           row.addView(title, new LinearLayout.LayoutParams(dp(30), LinearLayout.LayoutParams.WRAP_CONTENT));

           alarmSwitches[i] = new Switch(this);
           alarmSwitches[i].setText("\u542f\u7528");
           alarmSwitches[i].setTextColor(text);
           row.addView(alarmSwitches[i], new LinearLayout.LayoutParams(dp(64), LinearLayout.LayoutParams.WRAP_CONTENT));

           alarmHourEdits[i] = edit(String.format(Locale.US, "%02d", 7 + i), InputType.TYPE_CLASS_NUMBER, 2);
           row.addView(alarmHourEdits[i], new LinearLayout.LayoutParams(0, dp(44), 1));

           TextView colon = label(":", 18, muted, true);
           colon.setGravity(Gravity.CENTER);
           row.addView(colon, new LinearLayout.LayoutParams(dp(14), LinearLayout.LayoutParams.WRAP_CONTENT));

           alarmMinuteEdits[i] = edit("30", InputType.TYPE_CLASS_NUMBER, 2);
           row.addView(alarmMinuteEdits[i], new LinearLayout.LayoutParams(0, dp(44), 1));

           alarmModeGroups[i] = modeGroup();
           addMode(alarmModeGroups[i], "AM");
           addMode(alarmModeGroups[i], "PM");
           row.addView(alarmModeGroups[i], new LinearLayout.LayoutParams(dp(86), LinearLayout.LayoutParams.WRAP_CONTENT));

           Button save = button("\u4fdd\u5b58", v -> syncAlarm(index));
           LinearLayout.LayoutParams saveLp = new LinearLayout.LayoutParams(dp(60), dp(44));
           saveLp.setMargins(dp(6), 0, 0, 0);
           row.addView(save, saveLp);

           block.addView(row);

           LinearLayout musicRow = horizontal();
           musicRow.setGravity(Gravity.CENTER_VERTICAL);
           musicRow.setPadding(0, dp(8), 0, 0);
           musicRow.addView(label("\u97f3\u4e50", 12, muted, true), new LinearLayout.LayoutParams(dp(40), LinearLayout.LayoutParams.WRAP_CONTENT));
           alarmTrackSpinners[i] = new Spinner(this);
           ArrayAdapter<String> trackAdapter = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, TRACK_LABELS);
           trackAdapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
           alarmTrackSpinners[i].setAdapter(trackAdapter);
           musicRow.addView(alarmTrackSpinners[i], new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
           block.addView(musicRow);

           box.addView(block);
       }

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


 
   private boolean unlockPromptShown;
   private boolean unlockAttempted;

   private void maybePromptUnlock() {
       if (lastUnlocked) {
           if (unlockAttempted) {
               toast("\u89e3\u9501\u6210\u529f");
               log("unlock succeeded");
           }
           unlockPromptShown = false;
           unlockAttempted = false;
           return;
       }
       if (unlockAttempted) {
           unlockAttempted = false;
           if (!lastMagnetPresent) {
               toast("\u89e3\u9501\u5931\u8d25\uff1a\u78c1\u94c1\u5df2\u79bb\u5f00");
           } else {
               toast("\u89e3\u9501\u5931\u8d25\uff1a\u5bc6\u7801\u9519\u8bef");
               promptUnlock();
           }
           return;
       }
       if (unlockPromptShown) return;
       unlockPromptShown = true;
       if (!lastMagnetPresent) {
           toast("\u8bf7\u5c06\u78c1\u94c1\u9760\u8fd1\u8bbe\u5907\u540e\u91cd\u8bd5\u89e3\u9501");
           return;
       }
       promptUnlock();
   }

   private void promptUnlock() {
       if (lastUnlocked) { toast("\u5df2\u89e3\u9501"); return; }
       if (!lastMagnetPresent) {
           toast("\u78c1\u94c1\u4e0d\u5728\u65c1\uff0c\u65e0\u6cd5\u89e3\u9501");
           return;
       }
       final EditText pinEdit = new EditText(this);
       pinEdit.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_VARIATION_PASSWORD);
       pinEdit.setSingleLine(true);
       pinEdit.setHint("\u8f93\u5165\u5bc6\u7801");
       pinEdit.setTextColor(text);
       pinEdit.setHintTextColor(muted);
       LinearLayout container = new LinearLayout(this);
       container.setOrientation(LinearLayout.VERTICAL);
       container.setPadding(dp(20), dp(16), dp(20), dp(8));
       container.addView(pinEdit, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
       new android.app.AlertDialog.Builder(this)
               .setTitle("\u89e3\u9501\u8bbe\u5907")
               .setView(container)
               .setPositiveButton("\u89e3\u9501", (d, w) -> doUnlock(pinEdit.getText().toString().trim()))
               .setNegativeButton("\u53d6\u6d88", (d, w) -> { unlockPromptShown = false; })
               .setOnCancelListener(d -> { unlockPromptShown = false; })
               .show();
   }

   private void doUnlock(String pin) {
       if (pin.isEmpty()) { toast("\u5bc6\u7801\u4e0d\u80fd\u4e3a\u7a7a"); unlockPromptShown = false; return; }
       unlockAttempted = true;
       try {
           JSONObject body = new JSONObject();
           body.put("pin", pin);
           sendCommand("unlock", body, "/api/command");
       } catch (JSONException e) {
           log("ERROR unlock: " + e.getMessage());
           unlockAttempted = false;
       }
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
   private void syncAlarm(int index) {
       try {
           if (index < 0 || index >= ALARM_COUNT) throw new IllegalArgumentException("\u95f9\u949f\u7f16\u53f7\u9519\u8bef");
           JSONObject body = new JSONObject();
           body.put("index", index);
           body.put("enabled", alarmSwitches[index].isChecked());
           int mode = lastUse24h ? 24 : selectedMode(alarmModeGroups[index]);
           body.put("hour", readHour(alarmHourEdits[index], mode));
           body.put("minute", readInt(alarmMinuteEdits[index], 0, 59, "\u95f9\u949f\u5206"));
           int trackIndex = alarmTrackSpinners[index].getSelectedItemPosition();
           body.put("track", trackIndex + 1);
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
           lastUse24h = use24h;

           if (root.has("temperature_c") && tempValue != null) {
               tempValue.setText(String.format(Locale.US, "%d", root.optInt("temperature_c")));
           }
           if (root.has("humidity_percent") && humidityValue != null) {
               humidityValue.setText(String.format(Locale.US, "%d", root.optInt("humidity_percent")));
           }

           JSONObject security = root.optJSONObject("security");
           boolean unlocked = false;
           boolean magnetPresent = false;
           if (security != null) {
               unlocked = security.optBoolean("unlocked", false);
               magnetPresent = security.optBoolean("magnet_present", false);
           } else if (root.has("unlocked")) {
               unlocked = root.optBoolean("unlocked", false);
           }
           lastUnlocked = unlocked;
           lastMagnetPresent = magnetPresent;
           if (lockStateValue != null) {
               lockStateValue.setText(unlocked ? "\u5df2\u89e3\u9501" : (magnetPresent ? "\u5df2\u9501\u5b9a(\u78c1\u94c1\u5728\u65c1)" : "\u5df2\u9501\u5b9a(\u78c1\u94c1\u4e0d\u5728)"));
               lockStateValue.setTextColor(unlocked ? green : (magnetPresent ? amber : muted));
           }
           if (unlockButton != null) unlockButton.setEnabled(!unlocked);

           JSONArray alarms = root.optJSONArray("alarms");
           int enabledCount = 0;
           StringBuilder alarmSummary = new StringBuilder();
           if (alarms != null) {
               for (int i = 0; i < ALARM_COUNT && i < alarms.length(); i++) {
                   JSONObject item = alarms.optJSONObject(i);
                   if (item == null) continue;
                   int index = item.optInt("index", i);
                   if (index < 0 || index >= ALARM_COUNT) continue;
                   int alarmHour = item.optInt("hour", 7 + index);
                   int alarmMinute = item.optInt("minute", 30);
                   boolean alarmEnabled = item.optBoolean("enabled", false);
                   int track = item.optInt("track", 1);
                   if (alarmSwitches[index] != null) alarmSwitches[index].setChecked(alarmEnabled);
                   if (alarmModeGroups[index] != null) {
                       setModeAndHour(alarmModeGroups[index], alarmHourEdits[index], alarmHour, use24h);
                   } else {
                       setText(alarmHourEdits[index], alarmHour, true);
                   }
                   setText(alarmMinuteEdits[index], alarmMinute, true);
                   if (alarmTrackSpinners[index] != null) {
                       int trackPos = Math.max(0, Math.min(TRACK_COUNT - 1, track - 1));
                       alarmTrackSpinners[index].setSelection(trackPos);
                   }
                   if (alarmEnabled) {
                       enabledCount++;
                       if (alarmSummary.length() > 0) alarmSummary.append("  ");
                       int dispHour = alarmHour;
                       String suffix = "";
                       if (!use24h) {
                           suffix = alarmHour < 12 ? "AM" : "PM";
                           dispHour = alarmHour % 12;
                           if (dispHour == 0) dispHour = 12;
                       }
                       alarmSummary.append(String.format(Locale.US, "#%d %02d:%02d%s", index + 1, dispHour, alarmMinute, suffix));
                   }
               }
           } else {
               JSONObject alarm = root.optJSONObject("alarm");
               if (alarm != null) {
                   int alarmHour = alarm.optInt("hour", 7);
                   int alarmMinute = alarm.optInt("minute", 30);
                   boolean alarmEnabled = alarm.optBoolean("enabled", false);
                   if (alarmSwitches[0] != null) alarmSwitches[0].setChecked(alarmEnabled);
                   setText(alarmHourEdits[0], alarmHour, true);
                   setText(alarmMinuteEdits[0], alarmMinute, true);
                   if (alarmEnabled) {
                       enabledCount = 1;
                       alarmSummary.append(String.format(Locale.US, "#1 %02d:%02d", alarmHour, alarmMinute));
                   }
               }
           }
           alarmValue.setText(enabledCount > 0 ? alarmSummary.toString() : "\u5168\u90e8\u672a\u542f\u7528");

           setBadge(useBle ? "BLE" : "WiFi", green);

           log("STATUS " + new SimpleDateFormat("HH:mm:ss", Locale.US).format(Calendar.getInstance().getTime()));

           maybePromptUnlock();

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
 
               gatt.requestMtu(512);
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

    private static String[] buildTrackLabels() {
        String[] labels = new String[TRACK_COUNT];
        for (int i = 0; i < TRACK_COUNT; i++) labels[i] = "T" + (i + 1);
        return labels;
    }
 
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



