package com.example.esp32calendar;

import org.json.JSONException;
import org.json.JSONObject;

import java.util.Calendar;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Local fuzzy intent matching + DeepSeek prompt helpers.
 * Returns a JSONObject that already contains "cmd" (ready for BLE sendCommand).
 */
public final class VoiceCommandParser {
    private VoiceCommandParser() {}

    public static String deepSeekSystemPrompt() {
        Calendar now = Calendar.getInstance();
        String today = String.format(Locale.US, "%04d-%02d-%02d %02d:%02d",
                now.get(Calendar.YEAR),
                now.get(Calendar.MONTH) + 1,
                now.get(Calendar.DAY_OF_MONTH),
                now.get(Calendar.HOUR_OF_DAY),
                now.get(Calendar.MINUTE));
        Calendar tom = (Calendar) now.clone();
        tom.add(Calendar.DAY_OF_MONTH, 1);
        String tomorrow = String.format(Locale.US, "%04d-%02d-%02d",
                tom.get(Calendar.YEAR), tom.get(Calendar.MONTH) + 1, tom.get(Calendar.DAY_OF_MONTH));

        return "你是 ESP32 万年历设备的指令解析器。用户用中文自然语言描述意图（可能很抽象）。"
                + "只输出一行 JSON，不要 markdown，不要解释。\n"
                + "【当前手机时间】" + today + "。『明天』=" + tomorrow + "。"
                + "计算相对日期必须基于这个时间，年份不要写错。\n"
                + "支持的 cmd 与字段：\n"
                + "1) open_menu — 打开主菜单\n"
                + "2) open_weather — 打开天气界面\n"
                + "3) open_smoke — 打开烟雾传感器界面\n"
                + "4) open_events — 打开事件界面\n"
                + "5) go_home — 返回主界面/时钟\n"
                + "6) set_time — 设置日期时间。字段 year,month,day,hour,minute,second(可选)。"
                + "不要填 weekday（设备自动算星期和农历）。hour 用 0-23。\n"
                + "7) set_time_format — 切换显示制式。字段 use_24h:true=24小时制，false=12小时/AM-PM。\n"
                + "8) set_alarm — 设置闹钟。字段 index(0-4，闹钟一=0…闹钟五=4)，"
                + "enabled(可选), hour(0-23可选), minute(可选), track(1-15可选，铃声)。"
                + "只改开关/铃声时可省略 hour/minute。\n"
                + "9) add_event — 添加事件。字段 content,year,month,day,hour,minute。"
                + "没说具体钟点时 hour=9,minute=0。『明天九点开会』→ content=开会 且日期=明天 hour=9。\n"
                + "10) delete_event — 删除匹配事件。一般只返回 content（模糊匹配标题即可），"
                + "不要带 year/month/day/hour/minute，除非用户明确说删某一天某一刻的事件。\n"
                + "11) clear_events — 清空全部事件。\n"
                + "12) set_wifi — 连接 WiFi。字段 ssid(必填), password(可空字符串)。"
                + "ssid 必须保持用户输入的原始大小写与空格，禁止改成全小写。\n"
                + "13) set_volume — 设置 DFPlayer 音量。字段 volume(0-30 绝对音量) 或 delta(相对增减，如 +5/-3)。"
                + "『音量调到20』→ volume:20；『大声一点』→ delta:3；『小声一点』→ delta:-3；"
                + "『最大音量』→ volume:30；『静音』→ volume:0。\n"
                + "无法判断时输出 {\"cmd\":\"unknown\"}。";
    }

    /** Local fuzzy match. Returns null if no confident match. */
    public static JSONObject matchLocal(String raw) {
        if (raw == null) return null;
        String text = normalize(raw);
        if (text.isEmpty()) return null;

        JSONObject nav = matchNavigation(text);
        if (nav != null) return nav;

        JSONObject wifi = matchWifi(raw, text);
        if (wifi != null) return wifi;

        JSONObject fmt = matchTimeFormat(text);
        if (fmt != null) return fmt;

        JSONObject time = matchSetTime(text);
        if (time != null) return time;

        JSONObject alarm = matchAlarm(text);
        if (alarm != null) return alarm;

        JSONObject volume = matchVolume(text);
        if (volume != null) return volume;

        JSONObject event = matchEvent(text);
        if (event != null) return event;

        return null;
    }

    public static JSONObject parseModelContent(String content) {
        if (content == null) return null;
        String s = content.trim();
        if (s.startsWith("```")) {
            int start = s.indexOf('{');
            int end = s.lastIndexOf('}');
            if (start >= 0 && end > start) {
                s = s.substring(start, end + 1);
            }
        }
        try {
            JSONObject obj = new JSONObject(s);
            if (!obj.has("cmd")) return null;
            String cmd = obj.optString("cmd", "").trim();
            if (cmd.isEmpty() || "unknown".equalsIgnoreCase(cmd)) return null;
            return obj;
        } catch (JSONException e) {
            return null;
        }
    }

    private static String normalize(String raw) {
        return raw.trim()
                .toLowerCase(Locale.ROOT)
                .replace(" ", "")
                .replace("\u3000", "")
                .replace("：", ":");
    }

    private static JSONObject cmd(String name) {
        try {
            return new JSONObject().put("cmd", name);
        } catch (JSONException e) {
            return null;
        }
    }

    private static boolean any(String text, String... keys) {
        for (String k : keys) {
            if (text.contains(k)) return true;
        }
        return false;
    }

    private static JSONObject matchNavigation(String text) {
        if (any(text, "返回主界面", "回到主界面", "回主界面", "返回时钟", "回到时钟",
                "回首页", "返回首页", "回到首页", "关闭菜单", "退出菜单", "gohome")) {
            return cmd("go_home");
        }
        if (any(text, "打开天气", "进入天气", "显示天气", "天气界面", "查看天气", "看天气")) {
            return cmd("open_weather");
        }
        if (any(text, "打开烟雾", "进入烟雾", "烟雾界面", "烟雾传感器", "查看烟雾", "看烟雾")) {
            return cmd("open_smoke");
        }
        if (any(text, "打开事件", "进入事件", "事件界面", "事件列表", "查看事件", "看事件")) {
            // Prefer open page unless clearly add/delete
            if (!any(text, "添加", "新增", "删除", "清空", "取消")) {
                return cmd("open_events");
            }
        }
        if (any(text, "打开菜单", "开菜单", "进入菜单", "显示菜单", "调出菜单",
                "主菜单", "功能列表", "openmenu")) {
            return cmd("open_menu");
        }
        if ("菜单".equals(text) || "天气".equals(text) || "烟雾".equals(text) || "事件".equals(text)) {
            if ("天气".equals(text)) return cmd("open_weather");
            if ("烟雾".equals(text)) return cmd("open_smoke");
            if ("事件".equals(text)) return cmd("open_events");
            return cmd("open_menu");
        }
        return null;
    }

    private static JSONObject matchTimeFormat(String text) {
        try {
            if (any(text, "24小时", "二十四小时", "24h", "24制")) {
                return new JSONObject().put("cmd", "set_time_format").put("use_24h", true);
            }
            if (any(text, "12小时", "十二小时", "12h", "12制", "上午下午", "ampm", "am/pm")) {
                return new JSONObject().put("cmd", "set_time_format").put("use_24h", false);
            }
            if (any(text, "切换到24", "改成24", "设为24")) {
                return new JSONObject().put("cmd", "set_time_format").put("use_24h", true);
            }
            if (any(text, "切换到12", "改成12", "设为12", "切换ampm", "切换am/pm")) {
                return new JSONObject().put("cmd", "set_time_format").put("use_24h", false);
            }
        } catch (JSONException ignored) {
        }
        return null;
    }

    private static JSONObject matchSetTime(String text) {
        // e.g. 设置时间2026年7月11日15点30分 / 把时间改成7月11号下午3点半
        if (!any(text, "设置时间", "修改时间", "改时间", "调时间", "对时", "校时", "把时间", "时间设为", "时间改成")) {
            return null;
        }
        Calendar now = Calendar.getInstance();
        int year = now.get(Calendar.YEAR);
        int month = now.get(Calendar.MONTH) + 1;
        int day = now.get(Calendar.DAY_OF_MONTH);
        int hour = now.get(Calendar.HOUR_OF_DAY);
        int minute = now.get(Calendar.MINUTE);
        int second = 0;

        Integer y = extractInt(text, "(\\d{4})\\s*年");
        if (y != null) year = y;
        Integer m = extractInt(text, "(\\d{1,2})\\s*月");
        if (m != null) month = m;
        Integer d = extractInt(text, "(\\d{1,2})\\s*[日号]");
        if (d != null) day = d;

        int[] hm = extractHourMinute(text);
        if (hm != null) {
            hour = hm[0];
            minute = hm[1];
        }
        Integer sec = extractInt(text, "(\\d{1,2})\\s*秒");
        if (sec != null) second = sec;

        // Digits form: 2026-07-11 15:30:00
        Matcher md = Pattern.compile("(\\d{4})[-/](\\d{1,2})[-/](\\d{1,2})").matcher(text);
        if (md.find()) {
            year = Integer.parseInt(md.group(1));
            month = Integer.parseInt(md.group(2));
            day = Integer.parseInt(md.group(3));
        }
        Matcher mt = Pattern.compile("(\\d{1,2}):(\\d{2})(?::(\\d{2}))?").matcher(text);
        if (mt.find()) {
            hour = Integer.parseInt(mt.group(1));
            minute = Integer.parseInt(mt.group(2));
            if (mt.group(3) != null) second = Integer.parseInt(mt.group(3));
        }

        if (text.contains("下午") || text.contains("晚上") || text.contains("傍晚")) {
            if (hour > 0 && hour < 12) hour += 12;
        } else if (text.contains("上午") || text.contains("早上") || text.contains("凌晨")) {
            if (hour == 12) hour = 0;
        }

        try {
            return new JSONObject()
                    .put("cmd", "set_time")
                    .put("year", year)
                    .put("month", month)
                    .put("day", day)
                    .put("hour", hour)
                    .put("minute", minute)
                    .put("second", second);
        } catch (JSONException e) {
            return null;
        }
    }

    private static JSONObject matchAlarm(String text) {
        if (!any(text, "闹钟", "闹铃")) return null;

        int index = parseAlarmIndex(text);
        if (index < 0) index = 0;

        try {
            JSONObject body = new JSONObject().put("cmd", "set_alarm").put("index", index);

            if (any(text, "关闭闹钟", "关掉闹钟", "禁用闹钟", "闹钟关闭", "停止闹钟", "取消闹钟")) {
                // "关闭闹钟一" vs clear - if has index words still set_alarm
                body.put("enabled", false);
                return body;
            }
            if (any(text, "打开闹钟", "开启闹钟", "启用闹钟", "闹钟打开", "闹钟开启")) {
                body.put("enabled", true);
                // may also have time below
            }

            Integer track = extractInt(text, "(?:铃声|音乐|曲目|track)\\s*(\\d{1,2})");
            if (track == null) track = extractInt(text, "第\\s*(\\d{1,2})\\s*(?:首|曲)");
            if (track != null && track >= 1 && track <= 15) {
                body.put("track", track);
            }

            int[] hm = extractHourMinute(text);
            if (hm != null) {
                body.put("hour", hm[0]);
                body.put("minute", hm[1]);
                if (!body.has("enabled")) body.put("enabled", true);
            }

            // Need at least one actionable field besides index
            if (!body.has("enabled") && !body.has("hour") && !body.has("track")) {
                return null;
            }
            return body;
        } catch (JSONException e) {
            return null;
        }
    }

    /**
     * Parse WiFi from original text to preserve SSID/password case.
     * @param raw original user text
     * @param normalized lowercased compact text for keyword checks
     */
    private static JSONObject matchWifi(String raw, String normalized) {
        if (!any(normalized, "wifi", "wi-fi", "无线网", "无线网络")) return null;
        if (!any(normalized, "连接", "连上", "加入", "配网", "设置wifi", "设置无线")) return null;
        try {
            // Keep original case/spaces; only normalize colon variants.
            String src = raw.trim().replace('：', ':');
            Matcher m = Pattern.compile(
                    "(?:连接|连上|加入|设置)?\\s*(?:到)?\\s*(?:wifi|wi-fi|无线网|无线网络)"
                            + "\\s*(?:名称|名|ssid)?\\s*(?:是|为|:)?\\s*(.+?)\\s*"
                            + "(?:密码|口令|pwd|password)\\s*(?:是|为|:)?\\s*(.+)",
                    Pattern.CASE_INSENSITIVE | Pattern.DOTALL).matcher(src);
            if (m.find()) {
                String ssid = cleanWifiToken(m.group(1));
                String pass = cleanWifiToken(m.group(2));
                if (!ssid.isEmpty()) {
                    return new JSONObject().put("cmd", "set_wifi").put("ssid", ssid).put("password", pass);
                }
            }
            Matcher m2 = Pattern.compile(
                    "(?:连接|连上|加入)\\s*(?:到)?\\s*(?:wifi|wi-fi|无线网)"
                            + "\\s*(?:名称|名|ssid)?\\s*(?:是|为|:)?\\s*([^密码口令]+)",
                    Pattern.CASE_INSENSITIVE | Pattern.DOTALL).matcher(src);
            if (m2.find()) {
                String ssid = cleanWifiToken(m2.group(1));
                if (!ssid.isEmpty()) {
                    return new JSONObject().put("cmd", "set_wifi").put("ssid", ssid).put("password", "");
                }
            }
        } catch (JSONException ignored) {
        }
        return null;
    }

    private static String cleanWifiToken(String s) {
        if (s == null) return "";
        String out = s.trim();
        // Remove leading labels accidentally captured, keep case of the rest.
        out = out.replaceFirst("^(?i)(名称|名|ssid)\\s*(是|为|:)?\\s*", "");
        out = out.replaceFirst("^(?i)(密码|口令|pwd|password)\\s*(是|为|:)?\\s*", "");
        return out.trim();
    }

    private static JSONObject matchVolume(String text) {
        if (!any(text, "音量", "声音", "静音", "大声", "小声", "调大", "调小", "开大", "开小")) {
            return null;
        }
        // Avoid stealing alarm/music track sentences unless clearly volume.
        if (any(text, "闹钟") && !any(text, "音量", "声音", "静音")) {
            return null;
        }
        try {
            if (any(text, "静音", "关闭声音", "关掉声音", "声音关掉")) {
                return new JSONObject().put("cmd", "set_volume").put("volume", 0);
            }
            if (any(text, "最大音量", "音量最大", "声音最大", "开到最大")) {
                return new JSONObject().put("cmd", "set_volume").put("volume", 30);
            }
            if (any(text, "最小音量", "音量最小", "声音最小")) {
                return new JSONObject().put("cmd", "set_volume").put("volume", 1);
            }

            Integer abs = extractInt(text, "音量\\s*(?:调到|设为|设置为|改成|到)?\\s*(\\d{1,2})");
            if (abs == null) abs = extractInt(text, "声音\\s*(?:调到|设为|设置为|改成|到)?\\s*(\\d{1,2})");
            if (abs == null) abs = extractInt(text, "(?:调到|设为|设置为|改成)\\s*(\\d{1,2})\\s*(?:级)?(?:音量|声音)?");
            if (abs != null) {
                int v = Math.max(0, Math.min(30, abs));
                return new JSONObject().put("cmd", "set_volume").put("volume", v);
            }

            if (any(text, "大声一点", "大一点", "调大", "开大", "音量加", "声音大", "提高音量", "增大音量")) {
                int delta = any(text, "很多", "一点") ? (text.contains("很多") ? 8 : 3) : 3;
                if (any(text, "大声一点", "大一点")) delta = 3;
                return new JSONObject().put("cmd", "set_volume").put("delta", delta);
            }
            if (any(text, "小声一点", "小一点", "调小", "开小", "音量减", "声音小", "降低音量", "减小音量")) {
                return new JSONObject().put("cmd", "set_volume").put("delta", -3);
            }
        } catch (JSONException ignored) {
        }
        return null;
    }

    private static JSONObject matchEvent(String text) {
        try {
            if (any(text, "清空事件", "清除全部事件", "删除全部事件", "清空所有事件", "清空事件列表")) {
                return cmd("clear_events");
            }
            // Match "删除开会" / "删掉提醒开会" / "删除事件开会" — not only "删除事件"
            if (any(text, "删除", "去掉", "移除", "删掉") && !any(text, "闹钟", "闹铃", "wifi", "密码")) {
                if (any(text, "全部", "所有", "清空")) {
                    return cmd("clear_events");
                }
                String content = extractQuotedOrAfter(text,
                        new String[]{"删除事件", "去掉事件", "移除事件", "删掉事件",
                                "删除提醒", "去掉提醒", "删除", "去掉", "移除", "删掉"});
                if (content == null || content.isEmpty()) {
                    content = text.replace("删除事件", "")
                            .replace("去掉事件", "")
                            .replace("移除事件", "")
                            .replace("删掉事件", "")
                            .replace("删除提醒", "")
                            .replace("去掉提醒", "")
                            .replace("删除", "")
                            .replace("去掉", "")
                            .replace("移除", "")
                            .replace("删掉", "")
                            .replace("事件", "")
                            .replace("提醒", "")
                            .trim();
                }
                content = stripTimeWordsFromContent(content)
                        .replace("事件", "")
                        .replace("提醒", "")
                        .trim();
                if (content.isEmpty()) return null;
                // Content-only delete — do NOT attach dates (LLM/local dates often mismatch).
                return new JSONObject().put("cmd", "delete_event").put("content", content);
            }

            boolean explicitAdd = any(text, "添加事件", "新增事件", "创建事件", "加个事件",
                    "记下事件", "添加一个事件", "提醒我", "记一下");
            // Implicit: 明天九点开会 / 今天下午三点体检
            boolean implicitAdd = !any(text, "删除", "清空", "打开事件", "进入事件", "事件界面")
                    && (any(text, "明天", "今天", "后天") || extractHourMinute(text) != null)
                    && looksLikeEventContent(text);

            if (!explicitAdd && !implicitAdd) {
                return null;
            }

            String content;
            if (explicitAdd) {
                content = extractQuotedOrAfter(text,
                        new String[]{"添加事件", "新增事件", "创建事件", "加个事件", "记下事件",
                                "添加一个事件", "提醒我", "记一下", "添加"});
                if (content == null) content = "";
            } else {
                content = text;
            }
            content = stripTimeWordsFromContent(content);
            if (content.isEmpty()) content = "事件";

            Calendar cal = Calendar.getInstance();
            if (text.contains("后天")) {
                cal.add(Calendar.DAY_OF_MONTH, 2);
            } else if (text.contains("明天")) {
                cal.add(Calendar.DAY_OF_MONTH, 1);
            }
            JSONObject body = new JSONObject()
                    .put("cmd", "add_event")
                    .put("content", content)
                    .put("year", cal.get(Calendar.YEAR))
                    .put("month", cal.get(Calendar.MONTH) + 1)
                    .put("day", cal.get(Calendar.DAY_OF_MONTH))
                    .put("hour", 9)
                    .put("minute", 0);
            fillEventDateTime(body, text);
            int[] hm = extractHourMinute(text);
            if (hm != null) {
                int hour = hm[0];
                if ((text.contains("下午") || text.contains("晚上") || text.contains("傍晚"))
                        && hour > 0 && hour < 12) {
                    hour += 12;
                }
                body.put("hour", hour);
                body.put("minute", hm[1]);
            }
            return body;
        } catch (JSONException e) {
            return null;
        }
    }

    private static boolean looksLikeEventContent(String text) {
        // Avoid matching pure navigation / alarm / time-set sentences
        if (any(text, "闹钟", "设置时间", "修改时间", "wifi", "打开", "进入", "返回", "切换")) {
            return false;
        }
        // Has some activity-like leftover after stripping time words
        String c = stripTimeWordsFromContent(text);
        return c.length() >= 2;
    }

    private static String stripTimeWordsFromContent(String content) {
        if (content == null) return "";
        return content
                .replaceAll("\\d{4}年", "")
                .replaceAll("\\d{1,2}月", "")
                .replaceAll("\\d{1,2}[日号]", "")
                .replaceAll("\\d{1,2}[:：]\\d{1,2}", "")
                .replaceAll("\\d{1,2}点半?", "")
                .replaceAll("\\d{1,2}分", "")
                .replaceAll("[零一二三四五六七八九十两]+点半?", "")
                .replaceAll("明天", "")
                .replaceAll("今天", "")
                .replaceAll("后天", "")
                .replaceAll("上午", "")
                .replaceAll("下午", "")
                .replaceAll("晚上", "")
                .replaceAll("傍晚", "")
                .replaceAll("添加事件", "")
                .replaceAll("新增事件", "")
                .replaceAll("提醒我", "")
                .trim();
    }

    private static void fillEventDateTime(JSONObject body, String text) throws JSONException {
        Integer y = extractInt(text, "(\\d{4})\\s*年");
        Integer m = extractInt(text, "(\\d{1,2})\\s*月");
        Integer d = extractInt(text, "(\\d{1,2})\\s*[日号]");
        if (y != null) body.put("year", y);
        if (m != null) body.put("month", m);
        if (d != null) body.put("day", d);
        if (text.contains("后天")) {
            Calendar cal = Calendar.getInstance();
            cal.add(Calendar.DAY_OF_MONTH, 2);
            body.put("year", cal.get(Calendar.YEAR));
            body.put("month", cal.get(Calendar.MONTH) + 1);
            body.put("day", cal.get(Calendar.DAY_OF_MONTH));
        } else if (text.contains("明天")) {
            Calendar cal = Calendar.getInstance();
            cal.add(Calendar.DAY_OF_MONTH, 1);
            body.put("year", cal.get(Calendar.YEAR));
            body.put("month", cal.get(Calendar.MONTH) + 1);
            body.put("day", cal.get(Calendar.DAY_OF_MONTH));
        }
    }

    private static String extractQuotedOrAfter(String text, String[] markers) {
        Matcher q = Pattern.compile("[“\"‘']([^”\"’']+)[”\"’']").matcher(text);
        if (q.find()) return q.group(1).trim();
        for (String m : markers) {
            int idx = text.indexOf(m);
            if (idx >= 0) {
                String rest = text.substring(idx + m.length()).trim();
                if (!rest.isEmpty()) return rest;
            }
        }
        return null;
    }

    private static int parseAlarmIndex(String text) {
        if (any(text, "闹钟一", "闹钟1", "第一个闹钟", "第1个闹钟", "闹钟壹")) return 0;
        if (any(text, "闹钟二", "闹钟2", "第二个闹钟", "第2个闹钟")) return 1;
        if (any(text, "闹钟三", "闹钟3", "第三个闹钟", "第3个闹钟")) return 2;
        if (any(text, "闹钟四", "闹钟4", "第四个闹钟", "第4个闹钟")) return 3;
        if (any(text, "闹钟五", "闹钟5", "第五个闹钟", "第5个闹钟")) return 4;
        Matcher m = Pattern.compile("闹钟\\s*([1-5一二三四五])").matcher(text);
        if (m.find()) {
            return cnDigit(m.group(1));
        }
        return -1;
    }

    private static int cnDigit(String s) {
        switch (s) {
            case "1": case "一": return 0;
            case "2": case "二": return 1;
            case "3": case "三": return 2;
            case "4": case "四": return 3;
            case "5": case "五": return 4;
            default: return 0;
        }
    }

    private static Integer extractInt(String text, String regex) {
        Matcher m = Pattern.compile(regex).matcher(text);
        if (m.find()) {
            try {
                return Integer.parseInt(m.group(1));
            } catch (Exception ignored) {
            }
        }
        return null;
    }

    /** Parse 7点30 / 七点半 / 7:30 / 十五点 etc. Returns [hour, minute] or null. */
    private static int[] extractHourMinute(String text) {
        Matcher m1 = Pattern.compile("(\\d{1,2})\\s*[:：]\\s*(\\d{1,2})").matcher(text);
        if (m1.find()) {
            return new int[]{Integer.parseInt(m1.group(1)), Integer.parseInt(m1.group(2))};
        }
        Matcher m2 = Pattern.compile("(\\d{1,2})\\s*点\\s*半").matcher(text);
        if (m2.find()) {
            return new int[]{Integer.parseInt(m2.group(1)), 30};
        }
        Matcher m3 = Pattern.compile("(\\d{1,2})\\s*点\\s*(\\d{1,2})\\s*分?").matcher(text);
        if (m3.find()) {
            return new int[]{Integer.parseInt(m3.group(1)), Integer.parseInt(m3.group(2))};
        }
        Matcher m4 = Pattern.compile("(\\d{1,2})\\s*点").matcher(text);
        if (m4.find()) {
            return new int[]{Integer.parseInt(m4.group(1)), 0};
        }

        // Chinese numerals: 七点半 / 八点
        Integer cnH = parseCnHour(text);
        if (cnH != null) {
            int minute = text.contains("半") ? 30 : 0;
            Integer cnM = parseCnMinute(text);
            if (cnM != null) minute = cnM;
            return new int[]{cnH, minute};
        }
        return null;
    }

    private static Integer parseCnHour(String text) {
        String[][] map = {
                {"零", "0"}, {"一", "1"}, {"二", "2"}, {"两", "2"}, {"三", "3"}, {"四", "4"},
                {"五", "5"}, {"六", "6"}, {"七", "7"}, {"八", "8"}, {"九", "9"},
                {"十", "10"}, {"十一", "11"}, {"十二", "12"}, {"十三", "13"}, {"十四", "14"},
                {"十五", "15"}, {"十六", "16"}, {"十七", "17"}, {"十八", "18"}, {"十九", "19"},
                {"二十", "20"}, {"二十一", "21"}, {"二十二", "22"}, {"二十三", "23"},
        };
        // longer first
        for (int i = map.length - 1; i >= 0; i--) {
            if (text.contains(map[i][0] + "点")) {
                return Integer.parseInt(map[i][1]);
            }
        }
        return null;
    }

    private static Integer parseCnMinute(String text) {
        Matcher m = Pattern.compile("点\\s*([一二三四五六七八九十零两\\d]{1,3})\\s*分").matcher(text);
        if (!m.find()) return null;
        String token = m.group(1);
        if (token.matches("\\d+")) return Integer.parseInt(token);
        return cnNumber(token);
    }

    private static Integer cnNumber(String s) {
        if (s == null || s.isEmpty()) return null;
        if ("十".equals(s)) return 10;
        if (s.startsWith("十")) {
            Integer ones = cnDigitValue(s.substring(1));
            return 10 + (ones == null ? 0 : ones);
        }
        if (s.contains("十")) {
            String[] parts = s.split("十", -1);
            Integer tens = cnDigitValue(parts[0]);
            Integer ones = parts.length > 1 ? cnDigitValue(parts[1]) : 0;
            return (tens == null ? 0 : tens) * 10 + (ones == null ? 0 : ones);
        }
        return cnDigitValue(s);
    }

    private static Integer cnDigitValue(String s) {
        if (s == null || s.isEmpty()) return null;
        switch (s) {
            case "零": case "0": return 0;
            case "一": case "1": return 1;
            case "二": case "两": case "2": return 2;
            case "三": case "3": return 3;
            case "四": case "4": return 4;
            case "五": case "5": return 5;
            case "六": case "6": return 6;
            case "七": case "7": return 7;
            case "八": case "8": return 8;
            case "九": case "9": return 9;
            default: return null;
        }
    }
}
