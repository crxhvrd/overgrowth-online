"""Measured fights between AIs: python -I Tools/aifight/run.py <name> <plan.json> <limit s> ['{"key": "value"}']
One small window per entry of the plan, at once (4 is fine). Logs go to test/aifight/<name>/; stats.py <name> reads them.
A plan entry: {"plan": "red,red|blue;...", "repeats": n, "round": s, "keys": {...}}; a fighter: species[@vanilla][@turtle]
[@jumper][:weapon], @vanilla = the classic AI, @old = Insane before 0.41.64, @off=<config key> = Insane without that switch. Swap the sides: "a|b;b|a". Never beside the user's game."""
import sys,os,time,re,json,collections
HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/"
sys.path.insert(0,HERE+"..")
from ogmp.instance import Instance,user_game_running
assert not user_game_running(),"the user's game is running"
out=HERE+'../../test/aifight/'+sys.argv[1]; os.makedirs(out,exist_ok=True)
plans=json.load(open(HERE+'plans/'+sys.argv[2])); limit=float(sys.argv[3]); extra=json.loads(sys.argv[4]) if len(sys.argv)>4 else {}
runs=[]
for i,(name,p) in enumerate(plans.items()):
    keys={"aio_test_plan":p["plan"],"aio_test_repeats":str(p["repeats"]),"aio_test_round_s":str(p.get("round",45)),"aio_debug_log":"true","skip_loading_pause":"true",
          "game_difficulty":"1","difficulty_preset":"Insane","insane_ai":"true","aio_test_warmup":"1","aio_test_overhaul":"1","ow_kind":"0","ow_time_on":"false","vsync":"0","limit_fps_in_game":"true","max_frame_rate":"60","renderer":"opengl","mute":"true"}
    keys.update(extra); keys.update(p.get("keys",{}))
    inst=Instance("aifight_"+name,index=i,level="aio_testkit/arena.xml",keys=keys,width=640,height=360,mods=[HERE+"aio_testkit"]); inst.start(); runs.append((name,inst))
end=time.time()+limit; left=dict(runs)
while left and time.time()<end:
    for n,inst in list(left.items()):
        log=inst.log()
        bad=next((l for l in log.splitlines() if "ERR:" in l or " ERR " in l or "ended with an exception" in l),"")
        if bad: print(n,"STOPPED, script error:",bad[30:300],flush=True); del left[n]; inst.stop(); continue
        if "[AIO-TEST] done" in log or not inst.alive(): print(n,"finished",round(time.time()-(end-limit)),"s",flush=True); del left[n]; inst.stop()
    time.sleep(2)
for n,inst in runs:
    if n in left: print(n,"cut at the time limit"); inst.stop()
    open(f"{out}/{n}.log","w",encoding="utf-8").write("\n".join(l for l in inst.log().splitlines() if "[AIO" in l or "ERR" in l or "[f]" in l or "[e][as]" in l))
