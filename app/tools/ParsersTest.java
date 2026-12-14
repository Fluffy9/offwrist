package app.bandrelay;
import java.util.*;
public class ParsersTest {
  static int fails=0;
  static void eq(Object a,Object b,String n){ if(!Objects.equals(a,b)){fails++;System.out.println("FAIL "+n+": "+a+" != "+b);} }
  public static void main(String[] x){
    long a=Parsers.parseDate("24.05.01 08:30:00"), b=Parsers.parseDate("2024-05-01 08:30:00"), c=Parsers.parseDate("2024.05.01 08:30:00");
    eq(a==b&&b==c&&a>0,true,"date forms");
    eq(Parsers.parseDate("garbage"),-1L,"bad date");
    eq(Parsers.parseDate("24.05.01")>0,true,"date only");
    Map<String,String> r=new HashMap<>(); r.put("date","24.05.01 08:30:00"); r.put("arrayDynamicHR","0 70 72 0 300 20 65");
    List<long[]> s=Parsers.heartSamples(r);
    eq(s.size(),3,"hr count"); eq(s.get(0)[1],70L,"hr0"); eq(s.get(1)[0]-s.get(0)[0],60000L,"gap"); eq(s.get(2)[0]-s.get(0)[0],5*60000L,"offset");
    eq(Parsers.heartSamples(null).size(),0,"null");
    Map<String,String> d=new HashMap<>(); d.put("date","24.05.01"); d.put("step","1234"); d.put("goal","8000"); d.put("distance","0.9"); d.put("calories","55.5");
    Parsers.DayTotal t=Parsers.dayTotal(d); eq(t.steps,1234,"steps"); eq(t.dayStart,Aggregates.dayStart(Parsers.parseDate("24.05.01")),"day");
    Map<String,String> sl=new HashMap<>(); sl.put("date","2024-05-01 23:00:00"); sl.put("arraySleepQuality","1 2 3"); sl.put("sleepUnitLength","1");
    Parsers.SleepSession ss=Parsers.sleep(sl); eq(ss.values.length,3,"sleep len");
    eq(Parsers.sleep(new HashMap<String,String>()),null,"sleep empty");
    long from=Aggregates.dayStart(a); long[] ts={from+1000,from+2000,from+3600000L+5}; int[] v={60,80,100};
    Aggregates.Buckets bk=Aggregates.bucket(ts,v,from,from+7200000L,3600000L);
    eq(bk.avg.length,2,"nb"); eq(bk.avg[0],70f,"avg0"); eq(bk.max[0],80f,"max0"); eq(bk.avg[1],100f,"avg1");
    Aggregates.Buckets e=Aggregates.bucket(new long[0],new int[0],from,from+3600000L,1800000L); eq(Float.isNaN(e.avg[0]),true,"nan");
    eq(Aggregates.duration(425),"7h 05m","dur"); eq(Aggregates.duration(9),"9m","dur2");
    eq(Aggregates.lowest(new int[]{70,55,90}),55,"low"); eq(Aggregates.average(new int[]{}),-1,"avg empty");
    Map<String,String> bm=new HashMap<>(); bm.put("batteryLevel","83"); eq(Parsers.batteryLevel(bm),83,"battery");
    bm.put("batteryLevel","250"); eq(Parsers.batteryLevel(bm),-1,"battery range"); eq(Parsers.batteryLevel("x"),-1,"battery bad");
    Map<String,String> vm=new HashMap<>(); vm.put("deviceVersion","0.3.2.1"); eq(Parsers.firmware(vm),"0.3.2.1","fw");
    vm.put("deviceVersion","a b"); eq(Parsers.firmware(vm),null,"fw bad");
    List<long[]> bp=new ArrayList<>(); long H=3600000L;
    bp.add(new long[]{0,90}); bp.add(new long[]{24*H,80}); bp.add(new long[]{48*H,70});
    eq(Math.round(Aggregates.batteryDaysLeft(bp)*10),70L,"battery days");
    bp.add(new long[]{60*H,100}); bp.add(new long[]{72*H,99});
    eq(Aggregates.batteryDaysLeft(bp)<0,true,"too short after charge");
    bp.add(new long[]{120*H,70});
    eq(Math.round(Aggregates.batteryDaysLeft(bp)*10)>0,true,"after charge estimate");
    eq(Aggregates.batteryDaysLeft(new ArrayList<long[]>()),-1.0,"empty");
    Map<String,String> o=new HashMap<>(); o.put("date","2026.11.26 20:00:00"); o.put("Blood_oxygen","97");
    eq(Parsers.spo2(o)[1],97L,"spo2"); o.put("Blood_oxygen","0"); eq(Parsers.spo2(o),null,"spo2 empty");
    Map<String,String> tm=new HashMap<>(); tm.put("date","2026.11.26 20:00:00"); tm.put("temperature","36.4");
    eq(Parsers.temperature(tm)[1],364L,"temp"); tm.put("temperature","364"); eq(Parsers.temperature(tm)[1],364L,"temp tenths");
    tm.put("temperature","12"); eq(Parsers.temperature(tm),null,"temp out of range");
    Map<String,String> sh=new HashMap<>(); sh.put("date","20.04.15 17:20:30"); sh.put("onceHeartValue","108");
    eq(Parsers.staticHr(sh)[1],108L,"static hr");
    Map<String,String> hv=new HashMap<>(); hv.put("date","2026.11.26 09:10:30"); hv.put("hrv","63"); hv.put("stress","40"); hv.put("vascularAging","30"); hv.put("highBP","118"); hv.put("lowBP","76"); hv.put("heartRate","68");
    long[] hr=Parsers.hrv(hv); eq(hr[1],63L,"hrv"); eq(hr[4],118L,"hrv bp");
    hv.put("hrv","0"); hv.put("stress","0"); hv.put("highBP","0"); eq(Parsers.hrv(hv),null,"empty hrv test");
    Map<String,String> dd=new HashMap<>(); dd.put("date","20.04.17"); dd.put("step","2647"); dd.put("distance","1.61"); dd.put("calories","79.64"); dd.put("ExerciseTime","19"); dd.put("goal","26");
    eq(Parsers.dayTotal(dd).activeMinutes,19,"active minutes");
    float[] ff={36.0f,37.0f}; Aggregates.Buckets fb=Aggregates.bucket(new long[]{from+1,from+2},ff,from,from+3600000L,3600000L); eq(fb.avg[0],36.5f,"float bucket");
    WearDetector w=new WearDetector(); long tt=0; int offs=0,ons=0;
    for(int i=0;i<30;i++){tt+=1000;int ev=w.sample(tt,70+(i%5),362); if((ev&WearDetector.EV_ON)!=0)ons++;}
    for(int i=0;i<10;i++){tt+=1000;int ev=w.sample(tt,74,i==0?324:320); if((ev&WearDetector.EV_OFF)!=0)offs++;}
    eq(ons,1,"java detector on"); eq(offs,1,"java detector off");
    tt+=120000; w.sample(tt,74,362); eq(w.state,WearDetector.OFF_WRIST,"still off after stall");
    for(int i=0;i<12;i++){tt+=1000;w.sample(tt,74,361);} eq(w.state,WearDetector.OFF_WRIST,"frozen hr stays off");
    tt+=1000; w.sample(tt,79,362); eq(w.state,WearDetector.ON_WRIST,"back on");
    WearDetector w2=new WearDetector(); long t2=0; for(int i=0;i<30;i++){t2+=1000;w2.sample(t2,70+(i%5),362);} w2.sample(t2+120000,74,362); eq(w2.state,WearDetector.ON_WRIST,"stall is not flatline");
    System.out.println(fails==0?"ALL PASS":"FAILURES "+fails); System.exit(fails);
  }
}
