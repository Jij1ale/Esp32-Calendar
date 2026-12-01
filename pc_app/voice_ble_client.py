from __future__ import annotations
import argparse, asyncio, json, re, tempfile, wave
from pathlib import Path
from bleak import BleakClient, BleakScanner

DEVICE_NAME="ESP32S3-Hardware"
VOICE_UUID="0000ff03-0000-1000-8000-00805f9b34fb"
COMMAND_UUID="0000ff02-0000-1000-8000-00805f9b34fb"
D={"零":0,"一":1,"二":2,"两":2,"三":3,"四":4,"五":5,"六":6,"七":7,"八":8,"九":9}

def number(s):
    if s.isdigit(): return int(s)
    if s=="十": return 10
    if "十" in s:
        a,b=s.split("十",1); return D.get(a,1)*10+D.get(b,0)
    return D.get(s)

def parse_command(text):
    s=re.sub(r"[，。,.!?！？\s]","",text)
    if "关闭闹钟" in s or "取消闹钟" in s:
        return {"cmd":"set_alarm","index":0,"enabled":False,"hour":7,"minute":30,"track":1}
    m=re.search(r"([零一二两三四五六七八九十\d]{1,3})点(?:(半)|([零一二两三四五六七八九十\d]{1,3})分?)?",s)
    if not m or ("闹钟" not in s and "提醒" not in s): return None
    h=number(m.group(1)); minute=30 if m.group(2) else number(m.group(3) or "0")
    if h is None or minute is None: return None
    if ("下午" in s or "晚上" in s) and h<12: h+=12
    if "中午" in s and h<11: h+=12
    if "凌晨" in s and h==12: h=0
    if not (0<=h<=23 and 0<=minute<=59): return None
    return {"cmd":"set_alarm","index":0,"enabled":True,"hour":h,"minute":minute,"track":1}

class Receiver:
    def __init__(self,client,model):
        self.client=client; self.model_name=model; self.model=None
        self.pcm=bytearray(); self.rate=16000; self.seq=0
    def notify(self,_sender,data):
        if not data:return
        if data[0]==1 and len(data)>=7:
            self.pcm.clear(); self.seq=0; self.rate=int.from_bytes(data[3:5],"little")
            print("开始接收语音")
        elif data[0]==2 and len(data)>=3:
            seq=int.from_bytes(data[1:3],"little")
            if seq!=self.seq: print(f"警告: 丢包 expected={self.seq} got={seq}")
            self.seq=(seq+1)&0xffff; self.pcm.extend(data[3:])
        elif data[0]==3: asyncio.create_task(self.run(bytes(self.pcm)))
    async def run(self,pcm):
        if not pcm:return
        path=Path(tempfile.gettempdir())/"esp32_voice.wav"
        with wave.open(str(path),"wb") as f:
            f.setnchannels(1); f.setsampwidth(2); f.setframerate(self.rate); f.writeframes(pcm)
        samples=len(pcm)//2
        if samples:
            import array
            arr=array.array("h"); arr.frombytes(pcm)
            peak=max(abs(x) for x in arr)
            mean=sum(abs(x) for x in arr)/samples
        else:
            peak=mean=0
        print(f"收到 {samples/self.rate:.2f}s peak={peak} mean={mean:.1f}，正在识别")
        if peak < 200:
            print("警告: 音量过低，接近静音")
        if self.model is None:
            from faster_whisper import WhisperModel
            self.model=WhisperModel(self.model_name,device="cpu",compute_type="int8")
        segments,_=await asyncio.to_thread(self.model.transcribe,str(path),language="zh",vad_filter=True,beam_size=5,condition_on_previous_text=False)
        text="".join(x.text for x in segments).strip(); print("识别结果:",text or "<空>")
        cmd=parse_command(text)
        if cmd is None: print("未匹配固定指令"); return
        payload=json.dumps(cmd,ensure_ascii=False,separators=(",",":")).encode()
        await self.client.write_gatt_char(COMMAND_UUID,payload,response=True); print("已发送:",cmd)

async def main(model):
    print("搜索ESP32……")
    dev=await BleakScanner.find_device_by_name(DEVICE_NAME,timeout=15)
    if dev is None: raise RuntimeError("未找到ESP32，设备可能正被手机占用")
    async with BleakClient(dev) as client:
        r=Receiver(client,model); await client.start_notify(VOICE_UUID,r.notify)
        print("已连接。请在ESP32助手页面点击开始说话。")
        while client.is_connected: await asyncio.sleep(1)

if __name__=="__main__":
    p=argparse.ArgumentParser(); p.add_argument("--model",default="small"); a=p.parse_args()
    try: asyncio.run(main(a.model))
    except KeyboardInterrupt: pass
