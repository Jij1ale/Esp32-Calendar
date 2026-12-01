package com.example.esp32calendar;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelUuid;
import android.speech.RecognitionListener;
import android.speech.RecognitionService;
import android.speech.RecognizerIntent;
import android.speech.SpeechRecognizer;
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
import java.util.ArrayList;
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
    private Spinner weekdaySpinner;
    private RadioGroup timeModeGroup, alarmModeGroup;
    private RadioButton time24Button, alarm24Button;
    private Switch alarmSwitch;
    private static final int REQUEST_SPEECH = 9;
    private static final String PREFS_NAME = "esp32_calendar";
    private static final String PREF_DEEPSEEK_KEY = "deepseek_api_key";
    private static final String DEEPSEEK_URL = "https://api.deepseek.com/chat/completions";
    private static final String DEEPSEEK_MODEL = "deepseek-chat";

    private TextView linkBadge, statusValue, alarmValue, logView, tempValue, humidityValue,
            smokeValue, smokeDetailValue, lockStateValue, voiceStatusView;
    private Button unlockButton, changePinButton, voiceListenButton;
    private SpeechRecognizer speechRecognizer;
    private boolean voiceListening;
    private boolean deepseekBusy;
    private boolean lastUse24h = true;
    private boolean lastMagnetPresent = false;
    private boolean lastUnlocked = false;
    private boolean controlsInitialized = false;

    private BluetoothAdapter bluetoothAdapter;
 








   private BluetoothLeScanner bleScanner;
    private BluetoothGatt bluetoothGatt;
    private BluetoothGattCharacteristic statusCharacteristic, commandCharacteristic;
    private boolean useBle;
    private boolean statusReadPending;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable bleStatusPoll = new Runnable() {
        @Override public void run() {
            if (useBle && statusCharacteristic != null && bluetoothGatt != null) {
                refreshStatus();
            }
            handler.postDelayed(this, 2000);
        }
    };
    private final Runnable statusReadTimeout = () -> {
        if (statusReadPending) {
            statusReadPending = false;
            setBadge("BLE", green);
            log("BLE status read timeout");
        }
    };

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

    @Override protected void onResume() {
        super.onResume();
        handler.removeCallbacks(bleStatusPoll);
        handler.post(bleStatusPoll);
    }

    @Override protected void onPause() {
        handler.removeCallbacks(bleStatusPoll);
        stopVoiceListening();
        super.onPause();
    }

    @Override protected void onDestroy() {
        stopVoiceListening();
        destroySpeechRecognizer();
        super.onDestroy();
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
 


       linkBadge = badge("Offline");
        header.addView(linkBadge);
        root.addView(header, matchWrap());




        root.addView(connectionPanel());
        root.addView(statusPanel());
 


       root.addView(envPanel());
       root.addView(timePanel());
        root.addView(alarmPanel());
        root.addView(eventPanel());
        root.addView(voicePanel());
        root.addView(logPanel());
 


       return scroll;
    }

 


   private View connectionPanel() {
        LinearLayout box = card();
        box.addView(label("\u4ec5\u901a\u8fc7 BLE \u4e0e ESP32 \u901a\u4fe1", 13, muted, false));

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

        LinearLayout smokeBox = vertical();
        smokeBox.setPadding(dp(12), dp(10), dp(12), dp(12));
        smokeBox.setBackground(new RoundedBg(field, line, dp(10)));
        LinearLayout smokeHeader = horizontal();
        smokeHeader.setGravity(Gravity.CENTER_VERTICAL);
        smokeHeader.addView(label("\u70df\u96fe\u6d53\u5ea6", 12, muted, true),
                new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        smokeValue = label("--", 28, amber, true);
        smokeHeader.addView(smokeValue);
        smokeBox.addView(smokeHeader);
        smokeDetailValue = label("\u539f\u59cb --  \u9608\u503c --", 12, muted, false);
        smokeDetailValue.setPadding(0, dp(6), 0, 0);
        smokeBox.addView(smokeDetailValue);
        LinearLayout.LayoutParams smokeLp = matchWrap();
        smokeLp.setMargins(0, dp(10), 0, 0);
        box.addView(smokeBox, smokeLp);

        LinearLayout lockRow = horizontal();
        lockRow.setGravity(Gravity.CENTER_VERTICAL);
        lockRow.setPadding(0, dp(12), 0, 0);
        lockRow.addView(label("\u9501\u5b9a\u72b6\u6001", 13, muted, true), new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        lockStateValue = label("\u672a\u8fde\u63a5", 14, muted, true);
        lockRow.addView(lockStateValue);
        unlockButton = button("\u89e3\u9501", v -> promptUnlock());
        unlockButton.setEnabled(false);
        LinearLayout.LayoutParams ulp = new LinearLayout.LayoutParams(dp(72), dp(40));
        ulp.setMargins(dp(8), 0, 0, 0);
        lockRow.addView(unlockButton, ulp);
        box.addView(lockRow);

        changePinButton = button("\u4fee\u6539\u89e3\u9501\u5bc6\u7801", v -> promptChangePin());
        changePinButton.setEnabled(false);
        LinearLayout.LayoutParams changePinLp = matchWrap();
        changePinLp.setMargins(0, dp(8), 0, 0);
        box.addView(changePinButton, changePinLp);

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
           block.setPadding(dp(10), dp(10), dp(10), dp(10));
           block.setBackground(new RoundedBg(field, line, dp(8)));

           LinearLayout header = horizontal();
           header.setGravity(Gravity.CENTER_VERTICAL);

           TextView title = label(String.format(Locale.US, "\u95f9\u949f %d", i + 1), 15, text, true);
           header.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));

           alarmSwitches[i] = new Switch(this);
           alarmSwitches[i].setText("\u542f\u7528");
           alarmSwitches[i].setTextColor(text);
           header.addView(alarmSwitches[i]);

           Button save = button("\u4fdd\u5b58", v -> syncAlarm(index));
           LinearLayout.LayoutParams saveLp = new LinearLayout.LayoutParams(dp(72), dp(40));
           saveLp.setMargins(dp(8), 0, 0, 0);
           header.addView(save, saveLp);
           block.addView(header);

           LinearLayout timeRow = horizontalInputs();

           alarmHourEdits[i] = edit(String.format(Locale.US, "%02d", 7 + i), InputType.TYPE_CLASS_NUMBER, 2);
           timeRow.addView(inputBlock("\u65f6", alarmHourEdits[i]), weighted());

           TextView colon = label(":", 18, muted, true);
           colon.setGravity(Gravity.CENTER);
           timeRow.addView(colon, new LinearLayout.LayoutParams(dp(18), dp(68)));

           alarmMinuteEdits[i] = edit("30", InputType.TYPE_CLASS_NUMBER, 2);
           timeRow.addView(inputBlock("\u5206", alarmMinuteEdits[i]), weighted());

           block.addView(timeRow);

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

           LinearLayout.LayoutParams blockLp = matchWrap();
           blockLp.setMargins(0, dp(10), 0, 0);
           box.addView(block, blockLp);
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

   private View voicePanel() {
       LinearLayout box = card();
       box.addView(label("\u8bed\u97f3\u63a7\u5236", 16, text, true));
       String keyHint = hasDeepSeekKey()
               ? "DeepSeek \u5df2\u914d\u7f6e\uff1a\u672c\u5730\u89c4\u5219\u4f18\u5148\uff0c\u5426\u5219\u8d70\u5927\u6a21\u578b"
               : "\u672a\u914d\u7f6e DeepSeek Key\uff1a\u4ec5\u672c\u5730\u8fd1\u4e49\u5339\u914d\uff1b\u53ef\u70b9\u300cAPI Key\u300d\u914d\u7f6e";
       voiceStatusView = label("\u63a8\u8350\u300c\u6587\u5b57\u547d\u4ee4\u300d\u8f93\u5165\u81ea\u7136\u8bed\u53e5\n" + keyHint, 13, muted, false);
       voiceStatusView.setPadding(0, dp(8), 0, 0);
       box.addView(voiceStatusView);
       LinearLayout row = buttonRow();
       voiceListenButton = button("\u5f00\u59cb\u8bf4\u8bdd", v -> toggleVoiceListening());
       Button textCmdButton = button("\u6587\u5b57\u547d\u4ee4", v -> promptTextCommand());
       LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1);
       LinearLayout.LayoutParams lp2 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1);
       lp2.setMargins(dp(8), 0, 0, 0);
       row.addView(voiceListenButton, lp);
       row.addView(textCmdButton, lp2);
       box.addView(row);
       LinearLayout row2 = buttonRow();
       Button apiKeyButton = button(hasDeepSeekKey() ? "API Key\u2713" : "API Key", v -> promptDeepSeekKey());
       row2.addView(apiKeyButton, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
       box.addView(row2);
       return box;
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

   private void toggleVoiceListening() {
       if (voiceListening) {
           stopVoiceListening();
           return;
       }
       startVoiceListening();
   }

   private Intent buildSpeechIntent() {
       Intent intent = new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH);
       intent.putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM);
       intent.putExtra(RecognizerIntent.EXTRA_LANGUAGE, "zh-CN");
       intent.putExtra(RecognizerIntent.EXTRA_LANGUAGE_PREFERENCE, "zh-CN");
       intent.putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, true);
       intent.putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 3);
       intent.putExtra(RecognizerIntent.EXTRA_PROMPT, "\u8bf7\u8bf4\uff1a\u6253\u5f00\u83dc\u5355");
       intent.putExtra(RecognizerIntent.EXTRA_CALLING_PACKAGE, getPackageName());
       return intent;
   }

   private boolean hasSpeechActivity() {
       return !getPackageManager()
               .queryIntentActivities(buildSpeechIntent(), 0)
               .isEmpty();
   }

   /** Prefer Google recognition service on Chinese OEM phones (iQOO/vivo). */
   private ComponentName findGoogleRecognitionService() {
       Intent intent = new Intent(RecognitionService.SERVICE_INTERFACE);
       java.util.List<ResolveInfo> list = getPackageManager().queryIntentServices(intent, 0);
       ComponentName fallback = null;
       if (list != null) {
           for (ResolveInfo info : list) {
               if (info.serviceInfo == null) continue;
               String pkg = info.serviceInfo.packageName;
               ComponentName cn = new ComponentName(pkg, info.serviceInfo.name);
               if ("com.google.android.googlequicksearchbox".equals(pkg)
                       || "com.google.android.tts".equals(pkg)
                       || pkg.contains("google")) {
                   return cn;
               }
               if (fallback == null) fallback = cn;
           }
       }
       // Known Google components if package is installed but not yet listed
       String[][] known = {
               {"com.google.android.googlequicksearchbox", "com.google.android.voicesearch.serviceapi.GoogleRecognitionService"},
               {"com.google.android.tts", "com.google.android.tts.service.GoogleTTSRecognitionService"},
       };
       for (String[] pair : known) {
           try {
               getPackageManager().getPackageInfo(pair[0], 0);
               return new ComponentName(pair[0], pair[1]);
           } catch (PackageManager.NameNotFoundException ignored) {
           }
       }
       return fallback;
   }

   private void startVoiceListening() {
       if (Build.VERSION.SDK_INT >= 23
               && checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
           requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, 8);
           toast("\u8bf7\u5148\u6388\u4e88\u9ea6\u514b\u98ce\u6743\u9650");
           return;
       }

       // Path 1: bind Google/OEM RecognitionService explicitly
       if (ensureSpeechRecognizer()) {
           voiceListening = true;
           if (voiceListenButton != null) {
               voiceListenButton.setText("\u505c\u6b62");
           }
           setVoiceStatus("\u6b63\u5728\u503e\u542c\u2026");
           log("voice: SpeechRecognizer listening");
           try {
               speechRecognizer.startListening(buildSpeechIntent());
               return;
           } catch (Exception e) {
               voiceListening = false;
               if (voiceListenButton != null) {
                   voiceListenButton.setText("\u5f00\u59cb\u8bf4\u8bdd");
               }
               log("voice SpeechRecognizer failed: " + e.getMessage());
               destroySpeechRecognizer();
           }
       }

       // Path 2: system speech UI
       if (hasSpeechActivity()) {
           try {
               setVoiceStatus("\u6b63\u5728\u6253\u5f00\u7cfb\u7edf\u8bed\u97f3\u8bc6\u522b\u2026");
               log("voice: launching system RecognizerIntent");
               startActivityForResult(buildSpeechIntent(), REQUEST_SPEECH);
               return;
           } catch (Exception e) {
               log("voice system intent failed: " + e.getMessage());
           }
       }

       // Path 3: text fallback
       setVoiceStatus("\u65e0\u53ef\u7528\u8bed\u97f3\u670d\u52a1\uff0c\u8bf7\u7528\u6587\u5b57\u547d\u4ee4\n\u63d0\u793a\uff1aiQOO \u9700\u540c\u65f6\u5b89\u88c5 Google App\uff0c\u5e76\u7ed9\u8bed\u97f3\u670d\u52a1\u5f00\u9ea6\u514b\u98ce");
       toast("\u8bf7\u5b89\u88c5 Google App\uff0c\u6216\u7528\u6587\u5b57\u547d\u4ee4");
       promptTextCommand();
   }

   private void stopVoiceListening() {
       if (speechRecognizer != null && voiceListening) {
           try {
               speechRecognizer.stopListening();
           } catch (Exception ignored) {
           }
       }
       voiceListening = false;
       if (voiceListenButton != null) {
           voiceListenButton.setText("\u5f00\u59cb\u8bf4\u8bdd");
       }
   }

   private void destroySpeechRecognizer() {
       if (speechRecognizer != null) {
           try {
               speechRecognizer.destroy();
           } catch (Exception ignored) {
           }
           speechRecognizer = null;
       }
   }

   private boolean ensureSpeechRecognizer() {
       if (speechRecognizer != null) {
           return true;
       }
       try {
           ComponentName google = findGoogleRecognitionService();
           if (google != null && Build.VERSION.SDK_INT >= 21) {
               speechRecognizer = SpeechRecognizer.createSpeechRecognizer(this, google);
               log("voice: using service " + google.flattenToShortString());
           } else if (SpeechRecognizer.isRecognitionAvailable(this)) {
               speechRecognizer = SpeechRecognizer.createSpeechRecognizer(this);
               log("voice: using default SpeechRecognizer");
           } else {
               return false;
           }
           speechRecognizer.setRecognitionListener(new RecognitionListener() {
               @Override public void onReadyForSpeech(Bundle params) {
                   setVoiceStatus("\u8bf7\u8bf4\u8bdd\u2026");
               }

               @Override public void onBeginningOfSpeech() {
                   setVoiceStatus("\u6b63\u5728\u8bc6\u522b\u2026");
               }

               @Override public void onRmsChanged(float rmsdB) { }

               @Override public void onBufferReceived(byte[] buffer) { }

               @Override public void onEndOfSpeech() {
                   setVoiceStatus("\u8bc6\u522b\u4e2d\u2026");
               }

               @Override public void onError(int error) {
                   voiceListening = false;
                   if (voiceListenButton != null) {
                       voiceListenButton.setText("\u5f00\u59cb\u8bf4\u8bdd");
                   }
                   String msg = voiceErrorMessage(error);
                   setVoiceStatus(msg);
                   log("voice error: " + msg + " (" + error + ")");
                   destroySpeechRecognizer();
                   if (error == SpeechRecognizer.ERROR_CLIENT
                           || error == SpeechRecognizer.ERROR_SERVER
                           || error == SpeechRecognizer.ERROR_NETWORK
                           || error == SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS) {
                       if (hasSpeechActivity()) {
                           try {
                               startActivityForResult(buildSpeechIntent(), REQUEST_SPEECH);
                               return;
                           } catch (Exception ignored) {
                           }
                       }
                       promptTextCommand();
                   }
               }

               @Override public void onResults(Bundle results) {
                   voiceListening = false;
                   if (voiceListenButton != null) {
                       voiceListenButton.setText("\u5f00\u59cb\u8bf4\u8bdd");
                   }
                   ArrayList<String> texts = results != null
                           ? results.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                           : null;
                   String best = (texts != null && !texts.isEmpty()) ? texts.get(0) : "";
                   handleVoiceResult(best);
               }

               @Override public void onPartialResults(Bundle partialResults) {
                   ArrayList<String> texts = partialResults != null
                           ? partialResults.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                           : null;
                   if (texts != null && !texts.isEmpty()) {
                       setVoiceStatus("\u542c\u5230: " + texts.get(0));
                   }
               }

               @Override public void onEvent(int eventType, Bundle params) { }
           });
           return true;
       } catch (Exception e) {
           log("voice init error: " + e.getMessage());
           destroySpeechRecognizer();
           return false;
       }
   }

   @Override
   protected void onActivityResult(int requestCode, int resultCode, Intent data) {
       super.onActivityResult(requestCode, resultCode, data);
       if (requestCode != REQUEST_SPEECH) {
           return;
       }
       if (resultCode != RESULT_OK || data == null) {
           setVoiceStatus("\u8bed\u97f3\u8bc6\u522b\u5df2\u53d6\u6d88");
           log("voice: system speech cancelled");
           return;
       }
       ArrayList<String> texts = data.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS);
       String best = (texts != null && !texts.isEmpty()) ? texts.get(0) : "";
       handleVoiceResult(best);
   }

   private void promptTextCommand() {
       final EditText input = new EditText(this);
       input.setSingleLine(false);
       input.setMinLines(2);
       input.setHint("\u7528\u81ea\u7136\u8bed\u8a00\u63cf\u8ff0\uff0c\u4f8b\u5982\uff1a\u5e2e\u6211\u628a\u90a3\u4e2a\u5217\u8868\u6253\u5f00");
       input.setTextColor(text);
       input.setHintTextColor(muted);
       input.setText("");
       LinearLayout container = new LinearLayout(this);
       container.setOrientation(LinearLayout.VERTICAL);
       container.setPadding(dp(20), dp(16), dp(20), dp(8));
       TextView tip = new TextView(this);
       tip.setText(hasDeepSeekKey()
               ? "\u5148\u672c\u5730\u5339\u914d\uff1b\u5339\u4e0d\u4e0a\u5219\u8c03 DeepSeek \u7406\u89e3\u62bd\u8c61\u8bf4\u6cd5"
               : "\u672a\u914d DeepSeek\uff1a\u4ec5\u672c\u5730\u8fd1\u4e49\u3002\u53ef\u5148\u70b9 API Key \u914d\u7f6e");
       tip.setTextColor(muted);
       tip.setTextSize(12);
       tip.setPadding(0, 0, 0, dp(8));
       container.addView(tip);
       container.addView(input, new LinearLayout.LayoutParams(
               LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
       new android.app.AlertDialog.Builder(this)
               .setTitle("\u6587\u5b57\u547d\u4ee4")
               .setView(container)
               .setPositiveButton("\u53d1\u9001", (d, w) -> handleVoiceResult(input.getText().toString()))
               .setNegativeButton("\u53d6\u6d88", null)
               .show();
   }

   private SharedPreferences prefs() {
       return getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
   }

   private boolean hasDeepSeekKey() {
       String key = prefs().getString(PREF_DEEPSEEK_KEY, "");
       return key != null && !key.trim().isEmpty();
   }

   private String getDeepSeekKey() {
       String key = prefs().getString(PREF_DEEPSEEK_KEY, "");
       return key == null ? "" : key.trim();
   }

   private void promptDeepSeekKey() {
       final EditText input = new EditText(this);
       input.setSingleLine(true);
       input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
       input.setHint("sk-...");
       input.setTextColor(text);
       input.setHintTextColor(muted);
       String existing = getDeepSeekKey();
       if (!existing.isEmpty()) {
           input.setText(existing);
           input.setSelection(existing.length());
       }
       LinearLayout container = new LinearLayout(this);
       container.setOrientation(LinearLayout.VERTICAL);
       container.setPadding(dp(20), dp(16), dp(20), dp(8));
       TextView tip = new TextView(this);
       tip.setText("Key \u4ec5\u4fdd\u5b58\u5728\u672c\u673a\uff0c\u4e0d\u4f1a\u5199\u5165\u4ee3\u7801\u4ed3\u5e93\u3002\u7528\u4e8e\u5c06\u81ea\u7136\u8bed\u8a00\u89e3\u6790\u4e3a\u8bbe\u5907\u6307\u4ee4\u3002");
       tip.setTextColor(muted);
       tip.setTextSize(12);
       tip.setPadding(0, 0, 0, dp(8));
       container.addView(tip);
       container.addView(input, new LinearLayout.LayoutParams(
               LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
       new android.app.AlertDialog.Builder(this)
               .setTitle("DeepSeek API Key")
               .setView(container)
               .setPositiveButton("\u4fdd\u5b58", (d, w) -> {
                   String key = input.getText().toString().trim();
                   prefs().edit().putString(PREF_DEEPSEEK_KEY, key).apply();
                   toast(key.isEmpty() ? "\u5df2\u6e05\u9664 API Key" : "API Key \u5df2\u4fdd\u5b58");
                   log(key.isEmpty() ? "DeepSeek key cleared" : "DeepSeek key saved");
                   setVoiceStatus(key.isEmpty()
                           ? "\u672a\u914d\u7f6e DeepSeek Key\uff1a\u4ec5\u672c\u5730\u8fd1\u4e49\u5339\u914d"
                           : "DeepSeek \u5df2\u914d\u7f6e\uff1a\u53ef\u7406\u89e3\u62bd\u8c61\u8bf4\u6cd5");
               })
               .setNeutralButton("\u6e05\u9664", (d, w) -> {
                   prefs().edit().remove(PREF_DEEPSEEK_KEY).apply();
                   toast("\u5df2\u6e05\u9664 API Key");
                   setVoiceStatus("\u672a\u914d\u7f6e DeepSeek Key");
               })
               .setNegativeButton("\u53d6\u6d88", null)
               .show();
   }

   private void handleVoiceResult(String text) {
       if (text == null) {
           text = "";
       }
       text = text.trim();
       if (text.isEmpty()) {
           setVoiceStatus("\u672a\u8bc6\u522b\u5230\u5185\u5bb9");
           log("voice: empty result");
           return;
       }
       setVoiceStatus("\u8bc6\u522b: " + text);
       log("voice: " + text);

       JSONObject local = VoiceCommandParser.matchLocal(text);
       if (local != null) {
           dispatchIntent(local, "local");
           return;
       }

       if (hasDeepSeekKey()) {
           if (deepseekBusy) {
               toast("DeepSeek \u8bf7\u6c42\u8fdb\u884c\u4e2d");
               return;
           }
           setVoiceStatus("\u672c\u5730\u672a\u5339\u914d\uff0c\u6b63\u5728\u8bf7\u6c42 DeepSeek\u2026");
           log("intent: calling DeepSeek");
           askDeepSeekIntent(text);
           return;
       }

       setVoiceStatus("\u672a\u7406\u89e3: " + text + "\n\u53ef\u914d\u7f6e DeepSeek API Key");
       log("voice: unmatched intent (no DeepSeek key)");
       toast("\u672a\u8bc6\u522b\uff0c\u53ef\u914d\u7f6e DeepSeek");
   }

   private void dispatchIntent(JSONObject intent, String source) {
       if (intent == null || !intent.has("cmd")) {
           toast("\u65e0\u6548\u6307\u4ee4");
           return;
       }
       try {
           sanitizeEventDates(intent);
           String cmd = intent.getString("cmd").trim();
           if (cmd.isEmpty() || "unknown".equalsIgnoreCase(cmd)) {
               setVoiceStatus("\u672a\u8bc6\u522b\u4e3a\u5df2\u77e5\u6307\u4ee4");
               return;
           }
           JSONObject body = new JSONObject();
           java.util.Iterator<String> keys = intent.keys();
           while (keys.hasNext()) {
               String k = keys.next();
               if (!"cmd".equals(k)) {
                   body.put(k, intent.get(k));
               }
           }
           sendCommand(cmd, body, "/api/command");
           setVoiceStatus("\u5df2\u53d1\u9001 " + cmd + "\uff08" + source + "\uff09");
           log("intent -> " + intent + " via " + source);
       } catch (Exception e) {
           log("ERROR " + e.getMessage());
           toast(e.getMessage());
           setVoiceStatus("\u53d1\u9001\u5931\u8d25: " + e.getMessage());
       }
   }

   /** Fix obviously wrong past years from LLM (e.g. 2025 when phone is 2026). */
   private void sanitizeEventDates(JSONObject intent) throws JSONException {
       if (intent == null) return;
       String cmd = intent.optString("cmd", "");
       if ("delete_event".equals(cmd)) {
           // Content-only delete is far more reliable; LLM dates often mismatch stored events.
           intent.remove("year");
           intent.remove("month");
           intent.remove("day");
           intent.remove("hour");
           intent.remove("minute");
           String content = intent.optString("content", "").trim();
           // Strip command prefixes only (do not wipe meaningful titles like "重要事件")
           content = content.replaceFirst("^(请)?(帮我)?(删除|去掉|移除|删掉)(掉|一下|了)?(事件|提醒)?", "")
                   .trim();
           if (content.isEmpty()) {
               content = intent.optString("content", "").trim();
           }
           if (!content.isEmpty()) {
               intent.put("content", content);
           }
           return;
       }
       if (!"add_event".equals(cmd)) return;
       if (!intent.has("year")) return;
       Calendar now = Calendar.getInstance();
       int year = intent.getInt("year");
       int month = intent.optInt("month", now.get(Calendar.MONTH) + 1);
       int day = intent.optInt("day", now.get(Calendar.DAY_OF_MONTH));
       int phoneYear = now.get(Calendar.YEAR);
       if (year < phoneYear - 1 || year > phoneYear + 5) {
           year = phoneYear;
           intent.put("year", year);
       }
       // If fully in the past vs phone now, bump to tomorrow 09:00 as fallback
       Calendar ev = Calendar.getInstance();
       ev.clear();
       ev.set(year, month - 1, day,
               intent.optInt("hour", 9), intent.optInt("minute", 0), 0);
       if (ev.getTimeInMillis() + 60_000L < now.getTimeInMillis()) {
           Calendar tom = (Calendar) now.clone();
           tom.add(Calendar.DAY_OF_MONTH, 1);
           intent.put("year", tom.get(Calendar.YEAR));
           intent.put("month", tom.get(Calendar.MONTH) + 1);
           intent.put("day", tom.get(Calendar.DAY_OF_MONTH));
           if (!intent.has("hour")) intent.put("hour", 9);
           if (!intent.has("minute")) intent.put("minute", 0);
           log("sanitized past add_event date -> tomorrow");
       }
   }

   private void askDeepSeekIntent(String userText) {
       deepseekBusy = true;
       final String apiKey = getDeepSeekKey();
       new Thread(() -> {
           try {
               String[] result = callDeepSeekForCommand(apiKey, userText);
               final String raw = result[0];
               final JSONObject parsed = VoiceCommandParser.parseModelContent(raw);
               runOnUiThread(() -> {
                   deepseekBusy = false;
                   if (raw != null && !raw.isEmpty()) {
                       log("DeepSeek raw: " + raw);
                   }
                   if (parsed == null) {
                       setVoiceStatus("DeepSeek \u672a\u8bc6\u522b\u4e3a\u5df2\u77e5\u6307\u4ee4\n\u539f\u6587: " + userText);
                       log("DeepSeek -> unknown");
                       toast("DeepSeek \u672a\u8bc6\u522b");
                       return;
                   }
                   dispatchIntent(parsed, "DeepSeek");
               });
           } catch (Exception e) {
               runOnUiThread(() -> {
                   deepseekBusy = false;
                   setVoiceStatus("DeepSeek \u8bf7\u6c42\u5931\u8d25: " + e.getMessage());
                   log("DeepSeek error: " + e.getMessage());
                   toast("DeepSeek \u5931\u8d25");
               });
           }
       }, "deepseek-intent").start();
   }

   /** Returns {rawContent}. Must not touch UI. */
   private String[] callDeepSeekForCommand(String apiKey, String userText) throws IOException, JSONException {
       String system = VoiceCommandParser.deepSeekSystemPrompt();

       JSONObject body = new JSONObject();
       body.put("model", DEEPSEEK_MODEL);
       body.put("temperature", 0.1);
       JSONArray messages = new JSONArray();
       messages.put(new JSONObject().put("role", "system").put("content", system));
       Calendar now = Calendar.getInstance();
       String datedUser = String.format(Locale.US,
               "【今天=%04d-%02d-%02d】用户说：%s",
               now.get(Calendar.YEAR), now.get(Calendar.MONTH) + 1, now.get(Calendar.DAY_OF_MONTH),
               userText);
       messages.put(new JSONObject().put("role", "user").put("content", datedUser));
       body.put("messages", messages);

       HttpURLConnection conn = (HttpURLConnection) new URL(DEEPSEEK_URL).openConnection();
       conn.setConnectTimeout(15000);
       conn.setReadTimeout(30000);
       conn.setRequestMethod("POST");
       conn.setDoOutput(true);
       conn.setRequestProperty("Content-Type", "application/json; charset=utf-8");
       conn.setRequestProperty("Authorization", "Bearer " + apiKey);
       byte[] payload = body.toString().getBytes(StandardCharsets.UTF_8);
       conn.setFixedLengthStreamingMode(payload.length);
       try (OutputStream os = conn.getOutputStream()) {
           os.write(payload);
       }

       int code = conn.getResponseCode();
       InputStream stream = code >= 200 && code < 300 ? conn.getInputStream() : conn.getErrorStream();
       String response = readStream(stream);
       if (code < 200 || code >= 300) {
           throw new IOException("HTTP " + code + ": " + response);
       }

       JSONObject root = new JSONObject(response);
       String content = root.getJSONArray("choices")
               .getJSONObject(0)
               .getJSONObject("message")
               .getString("content")
               .trim();
       return new String[]{content};
   }

   private static String readStream(InputStream stream) throws IOException {
       if (stream == null) return "";
       StringBuilder sb = new StringBuilder();
       try (BufferedReader reader = new BufferedReader(new InputStreamReader(stream, StandardCharsets.UTF_8))) {
           String line;
           while ((line = reader.readLine()) != null) {
               sb.append(line);
           }
       }
       return sb.toString();
   }

   private void setVoiceStatus(String s) {
       if (Looper.myLooper() != Looper.getMainLooper()) {
           handler.post(() -> setVoiceStatus(s));
           return;
       }
       if (voiceStatusView != null) {
           voiceStatusView.setText(s);
       }
   }

   private static String voiceErrorMessage(int error) {
       switch (error) {
           case SpeechRecognizer.ERROR_AUDIO: return "\u5f55\u97f3\u9519\u8bef";
           case SpeechRecognizer.ERROR_CLIENT: return "\u5ba2\u6237\u7aef\u9519\u8bef";
           case SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS: return "\u7f3a\u5c11\u9ea6\u514b\u98ce\u6743\u9650";
           case SpeechRecognizer.ERROR_NETWORK: return "\u7f51\u7edc\u9519\u8bef";
           case SpeechRecognizer.ERROR_NETWORK_TIMEOUT: return "\u7f51\u7edc\u8d85\u65f6";
           case SpeechRecognizer.ERROR_NO_MATCH: return "\u672a\u5339\u914d\u8bed\u97f3";
           case SpeechRecognizer.ERROR_RECOGNIZER_BUSY: return "\u8bc6\u522b\u5668\u5fd9";
           case SpeechRecognizer.ERROR_SERVER: return "\u670d\u52a1\u5668\u9519\u8bef";
           case SpeechRecognizer.ERROR_SPEECH_TIMEOUT: return "\u672a\u68c0\u6d4b\u5230\u8bed\u97f3";
           default: return "\u8bc6\u522b\u5931\u8d25";
       }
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

   private void promptChangePin() {
       if (!useBle || bluetoothGatt == null || commandCharacteristic == null) {
           toast("\u8bf7\u5148\u8fde\u63a5 BLE");
           return;
       }
       if (!lastUnlocked) {
           toast("\u8bf7\u5148\u89e3\u9501 ESP32");
           return;
       }

       LinearLayout container = vertical();
       container.setPadding(dp(20), dp(12), dp(20), 0);
       EditText oldPin = passwordEdit("\u65e7\u5bc6\u7801");
       EditText newPin = passwordEdit("\u65b0\u5bc6\u7801\uff084-16\u4f4d\uff09");
       EditText confirmPin = passwordEdit("\u518d\u6b21\u8f93\u5165\u65b0\u5bc6\u7801");
       container.addView(oldPin, matchWrap());
       container.addView(newPin, matchWrap());
       container.addView(confirmPin, matchWrap());

       android.app.AlertDialog dialog = new android.app.AlertDialog.Builder(this)
               .setTitle("\u4fee\u6539\u89e3\u9501\u5bc6\u7801")
               .setView(container)
               .setPositiveButton("\u4fdd\u5b58", null)
               .setNegativeButton("\u53d6\u6d88", null)
               .create();
       dialog.setOnShowListener(d -> dialog.getButton(android.app.AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
           String oldValue = oldPin.getText().toString().trim();
           String newValue = newPin.getText().toString().trim();
           String confirmValue = confirmPin.getText().toString().trim();
           if (oldValue.isEmpty()) { toast("\u8bf7\u8f93\u5165\u65e7\u5bc6\u7801"); return; }
           if (newValue.length() < 4 || newValue.length() > 16) { toast("\u65b0\u5bc6\u7801\u957f\u5ea6\u5fc5\u987b\u4e3a4-16\u4f4d"); return; }
           if (!newValue.equals(confirmValue)) { toast("\u4e24\u6b21\u8f93\u5165\u7684\u65b0\u5bc6\u7801\u4e0d\u4e00\u81f4"); return; }
           try {
               JSONObject body = new JSONObject();
               body.put("old_pin", oldValue);
               body.put("new_pin", newValue);
               sendCommand("set_security", body, "/api/security");
               toast("\u4fee\u6539\u5bc6\u7801\u6307\u4ee4\u5df2\u53d1\u9001");
               dialog.dismiss();
           } catch (JSONException e) {
               toast("\u4fee\u6539\u5bc6\u7801\u5931\u8d25");
           }
       }));
       dialog.show();
   }

   private EditText passwordEdit(String hint) {
       EditText input = edit("", InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_VARIATION_PASSWORD, 16);
       input.setHint(hint);
       LinearLayout.LayoutParams lp = matchHeightNoMargin(48);
       lp.setMargins(0, dp(6), 0, 0);
       input.setLayoutParams(lp);
       return input;
   }

   private void refreshStatus() {
 
       if (useBle && statusCharacteristic != null && bluetoothGatt != null) {
           if (statusReadPending) return;
           statusReadPending = bluetoothGatt.readCharacteristic(statusCharacteristic);
           if (statusReadPending) {
               handler.removeCallbacks(statusReadTimeout);
               handler.postDelayed(statusReadTimeout, 3500);
           } else {
               log("BLE read status failed to queue");
               setBadge("BLE", green);
           }

           return;

       }
       setBadge("Offline", amber);
       toast("\u8bf7\u5148\u8fde\u63a5 BLE");
 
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
           // Alarm commands always use 24-hour values. The ESP32 decides how to display them.
           body.put("hour", readInt(alarmHourEdits[index], 0, 23, "\u95f9\u949f\u65f6"));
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

       if (!"unlock".equals(cmd) && !lastUnlocked) {
           log("BLOCKED " + cmd + " (device locked)");
           toast("ESP32\u5c1a\u672a\u89e3\u9501\uff0c\u8bf7\u5148\u89e3\u9501");
           if (lastMagnetPresent) promptUnlock();
           return;
       }
 
       if (useBle && commandCharacteristic != null && bluetoothGatt != null) {
 
           body.put("cmd", cmd);
 
           commandCharacteristic.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
 
           commandCharacteristic.setValue(body.toString().getBytes(StandardCharsets.UTF_8));
 
           boolean queued = bluetoothGatt.writeCharacteristic(commandCharacteristic);
 
           log((queued ? "BLE write queued " : "BLE write failed to queue ") + body);
 
           if (!queued) setBadge("Write fail", amber);
 
           return;
 
       }
 
       toast("\u8bf7\u5148\u8fde\u63a5 BLE");
       setBadge("Offline", amber);
 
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
               if (!controlsInitialized) {
                   setText(yearEdit, time.optInt("year"), false);
                   setText(monthEdit, time.optInt("month"), true);
                   setText(dayEdit, time.optInt("day"), true);
                   setModeAndHour(timeModeGroup, hourEdit, hour, use24h);
                   setText(minuteEdit, time.optInt("minute"), true);
                   setText(secondEdit, time.optInt("second"), true);
               }
           }
           lastUse24h = use24h;

           if (root.has("temperature_c") && tempValue != null) {
               tempValue.setText(String.format(Locale.US, "%d", root.optInt("temperature_c")));
           }
           if (root.has("humidity_percent") && humidityValue != null) {
               humidityValue.setText(String.format(Locale.US, "%d", root.optInt("humidity_percent")));
           }

           JSONObject smoke = root.optJSONObject("smoke");
           if (smoke != null) {
               int filtered = smoke.optInt("filtered", smoke.optInt("raw", 0));
               int raw = smoke.optInt("raw", filtered);
               int threshold = smoke.optInt("threshold", 0);
               boolean alarmActive = smoke.optBoolean("alarm_active", false);
               if (smokeValue != null) {
                   smokeValue.setText(String.valueOf(filtered));
                   smokeValue.setTextColor(alarmActive ? Color.RED : amber);
               }
               if (smokeDetailValue != null) {
                   smokeDetailValue.setText(String.format(Locale.US,
                           "\u539f\u59cb %d  \u9608\u503c %d%s",
                           raw, threshold, alarmActive ? "  \u8b66\u62a5" : ""));
               }
           } else {
               JSONObject state = root.optJSONObject("status");
               if (state != null && state.has("smoke_value") && smokeValue != null) {
                   smokeValue.setText(String.valueOf(state.optInt("smoke_value")));
               }
           }

           JSONObject security = root.optJSONObject("security");
           boolean unlocked = false;
           boolean magnetPresent = false;
           if (security != null) {
               unlocked = security.optBoolean("unlocked",
                       security.optBoolean("user_unlocked", false));
               magnetPresent = security.optBoolean("magnet_present", false);
           } else if (root.has("unlocked") || root.has("user_unlocked")) {
               unlocked = root.optBoolean("unlocked",
                       root.optBoolean("user_unlocked", false));
               magnetPresent = root.optBoolean("magnet_present", false);
           }
           lastUnlocked = unlocked;
           lastMagnetPresent = magnetPresent;
           if (lockStateValue != null) {
               lockStateValue.setText(unlocked ? "\u5df2\u89e3\u9501" : (magnetPresent ? "\u5df2\u9501\u5b9a(\u78c1\u94c1\u5728\u65c1)" : "\u5df2\u9501\u5b9a(\u78c1\u94c1\u4e0d\u5728)"));
               lockStateValue.setTextColor(unlocked ? green : (magnetPresent ? amber : muted));
           }
           if (unlockButton != null) unlockButton.setEnabled(!unlocked);
           if (changePinButton != null) changePinButton.setEnabled(unlocked);

           JSONArray alarms = root.optJSONArray("alarms");
           int enabledCount = 0;
           StringBuilder alarmSummary = new StringBuilder();
           if (alarms != null) {
               for (int i = 0; i < ALARM_COUNT && i < alarms.length(); i++) {
                   JSONObject item = alarms.optJSONObject(i);
                   if (item == null) continue;
                   int index = item.optInt("index", item.optInt("i", i));
                   if (index < 0 || index >= ALARM_COUNT) continue;
                   int alarmHour = item.optInt("hour", item.optInt("h", 7 + index));
                   int alarmMinute = item.optInt("minute", item.optInt("m", 30));
                   boolean alarmEnabled = item.optBoolean("enabled", item.optBoolean("e", false));
                   int track = item.optInt("track", item.optInt("t", 1));
                   if (!controlsInitialized) {
                       if (alarmSwitches[index] != null) alarmSwitches[index].setChecked(alarmEnabled);
                       setText(alarmHourEdits[index], alarmHour, true);
                       setText(alarmMinuteEdits[index], alarmMinute, true);
                       if (alarmTrackSpinners[index] != null) {
                           int trackPos = Math.max(0, Math.min(TRACK_COUNT - 1, track - 1));
                           alarmTrackSpinners[index].setSelection(trackPos);
                       }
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
                   if (!controlsInitialized) {
                       if (alarmSwitches[0] != null) alarmSwitches[0].setChecked(alarmEnabled);
                       setText(alarmHourEdits[0], alarmHour, true);
                       setText(alarmMinuteEdits[0], alarmMinute, true);
                   }
                   if (alarmEnabled) {
                       enabledCount = 1;
                       alarmSummary.append(String.format(Locale.US, "#1 %02d:%02d", alarmHour, alarmMinute));
                   }
               }
           }
           alarmValue.setText(enabledCount > 0 ? alarmSummary.toString() : "\u5168\u90e8\u672a\u542f\u7528");
           controlsInitialized = true;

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
               statusReadPending = false;
               handler.removeCallbacks(statusReadTimeout);
 
               runOnUiThread(() -> {
                   lastUnlocked = false;
                   lastMagnetPresent = false;
                   controlsInitialized = false;
                   unlockAttempted = false;
                   unlockPromptShown = false;
                   setBadge("Offline", amber);
                   if (lockStateValue != null) {
                       lockStateValue.setText("\u672a\u8fde\u63a5");
                       lockStateValue.setTextColor(muted);
                   }
                   if (unlockButton != null) unlockButton.setEnabled(false);
                   if (changePinButton != null) changePinButton.setEnabled(false);
               });
 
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
               statusReadPending = false;
               handler.removeCallbacks(statusReadTimeout);
               if (status == BluetoothGatt.GATT_SUCCESS) {
                   String json = new String(characteristic.getValue(), StandardCharsets.UTF_8);
                   runOnUiThread(() -> applyStatus(json));
               } else {
                   runOnUiThread(() -> log("BLE status read error=" + status));
               }
 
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

   @Override
   public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
       super.onRequestPermissionsResult(requestCode, permissions, grantResults);
       if (requestCode == 8) {
           boolean granted = grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED;
           if (granted) {
               log("RECORD_AUDIO granted");
               startVoiceListening();
           } else {
               setVoiceStatus("\u9700\u8981\u9ea6\u514b\u98ce\u6743\u9650\u624d\u80fd\u8bed\u97f3\u63a7\u5236");
               toast("\u9700\u8981\u9ea6\u514b\u98ce\u6743\u9650");
           }
       }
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
 
   private void log(String s) {
       if (Looper.myLooper() != Looper.getMainLooper()) {
           handler.post(() -> log(s));
           return;
       }
       if (logView == null) return;
       String old = logView.getText().toString();
       String next = "[" + new SimpleDateFormat("HH:mm:ss", Locale.US).format(Calendar.getInstance().getTime()) + "] " + s;
       logView.setText(next + (old.isEmpty() ? "" : "\n" + old));
   }
 
   private void toast(String s) {
       if (Looper.myLooper() != Looper.getMainLooper()) {
           handler.post(() -> toast(s));
           return;
       }
       Toast.makeText(this, s, Toast.LENGTH_SHORT).show();
   }
 
   private void setText(EditText edit, int value, boolean twoDigits) { if (edit != null) edit.setText(twoDigits ? String.format(Locale.US, "%02d", value) : String.valueOf(value)); }
 
   private LinearLayout.LayoutParams matchWrap() { return new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT); }
 
   private LinearLayout.LayoutParams matchHeight(int h) { LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(h)); lp.setMargins(0, dp(12), 0, 0); return lp; }
 
   private LinearLayout.LayoutParams matchHeightNoMargin(int h) { return new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(h)); }
 
   private LinearLayout.LayoutParams weighted() { LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1); lp.setMargins(0, 0, dp(8), 0); return lp; }
 
   private int dp(int value) { return (int)(value * getResources().getDisplayMetrics().density + 0.5f); }
}



