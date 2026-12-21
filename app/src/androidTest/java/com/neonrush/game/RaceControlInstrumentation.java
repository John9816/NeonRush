package com.neonrush.game;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

import java.lang.reflect.Method;
import java.util.Map;

/** Dependency-free device tests; all touch events go through the real Android window. */
public final class RaceControlInstrumentation extends Instrumentation {
    private MainActivity activity;
    private final StringBuilder results = new StringBuilder();
    private int passed;
    private long downTime;
    private Map<String, ?> originalPrefs;

    @Override public void onCreate(Bundle arguments) { super.onCreate(arguments); start(); }
    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            originalPrefs=getTargetContext().getSharedPreferences("apex",0).getAll();
            activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            waitFor(() -> MainActivity.nativeReady() && activity.hasWindowFocus(),8000,"GL ready/focus");
            onMain(() -> assertChinese(activity.getWindow().getDecorView()));
            for(int i=0;i<6;i++) {
                String info=MainActivity.nativeCarModelInfo(i);
                check(!info.matches(".*[A-Za-z].*"),"untranslated car: "+info);
            }
            pass("菜单与六款车辆资料全中文");
            startRace("街头竞速");
            if(findDescription("自动油门已开启")!=null)clickDescription("自动油门已开启");
            float[] cars=new float[48];MainActivity.nativeGetCars(cars);
            check(MainActivity.nativeCarCount()==6,"six cars on grid");
            for(int i=0;i<6;i++)for(int j=i+1;j<6;j++){
                float dx=cars[i*8]-cars[j*8],dz=cars[i*8+1]-cars[j*8+1];
                check(dx*dx+dz*dz>0.000001f,"overlapping grid slots "+i+"/"+j);
            }
            pass("六车起跑位置不重叠");
            startRace("计时挑战");
            waitFor(() -> MainActivity.nativeCountdown()<=0,6000,"countdown");
            SystemClock.sleep(300);check(MainActivity.nativeSpeedKmh()<0.25f,"manual mode auto accelerates");
            expect(0,0,0,0);pass("手动模式不踩油门静止");

            Point gas=point("油门，"),right=point("向右转向"),left=point("向左转向");
            touch(MotionEvent.ACTION_DOWN,new Point[]{gas});expect(0,1,0,0);
            SystemClock.sleep(700);check(MainActivity.nativeSpeedKmh()>3,"gas did not accelerate");
            pass("油门按住确实加速");
            float heading=telemetry()[4];
            touch(MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,right});
            expect(1,1,0,0);SystemClock.sleep(350);
            float[] observed=telemetry();
            check(observed[5]<-0.5f && angle(observed[4]-heading)<-0.01f,"right touch did not turn right");
            pass("双指油门+右转：输入与实际车头方向正确");
            touch(MotionEvent.ACTION_POINTER_UP|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,right});
            expect(0,1,0,0);pass("松开转向不丢失另一指油门");
            heading=telemetry()[4];
            touch(MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,left});
            expect(-1,1,0,0);SystemClock.sleep(400);observed=telemetry();
            check(observed[5]>0.5f && angle(observed[4]-heading)>0.01f,"left touch did not turn left");
            pass("双指油门+左转：实际车头方向正确");
            touch(MotionEvent.ACTION_POINTER_UP|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,left});
            touch(MotionEvent.ACTION_UP,new Point[]{gas});expect(0,0,0,0);
            SystemClock.sleep(350);check(Math.abs(telemetry()[5])<0.04f,"steering did not return to centre");
            float coast=MainActivity.nativeSpeedKmh();SystemClock.sleep(350);
            check(MainActivity.nativeSpeedKmh()<coast,"gas release did not coast");
            pass("松手回正、松油门滑行减速");

            touch(MotionEvent.ACTION_DOWN,new Point[]{gas});SystemClock.sleep(300);
            Point brake=point("刹车，");float before=MainActivity.nativeSpeedKmh();
            touch(MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,brake});
            expect(0,0,1,0);SystemClock.sleep(500);
            check(MainActivity.nativeSpeedKmh()<before-1,"brake did not reduce speed");
            pass("双指油门+刹车：刹车优先且实际减速");
            touch(MotionEvent.ACTION_POINTER_UP|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,brake});
            expect(0,1,0,0);
            touch(MotionEvent.ACTION_UP,new Point[]{gas});expect(0,0,0,0);
            pass("刹车释放后仍按住的油门可恢复");

            Point boost=point("氮气，");float charge=MainActivity.nativeBoost();
            touch(MotionEvent.ACTION_DOWN,new Point[]{boost});expect(0,1,0,1);SystemClock.sleep(250);
            check(MainActivity.nativeBoost()<charge,"boost did not consume charge");
            touch(MotionEvent.ACTION_CANCEL,new Point[]{boost});expect(0,0,0,0);
            pass("氮气实际消耗能量，ACTION_CANCEL 完全释放");

            touch(MotionEvent.ACTION_DOWN,new Point[]{right});expect(1,0,0,0);
            Point outside=new Point(right.id,right.x,activity.getWindow().getDecorView().getHeight()*0.4f);
            touch(MotionEvent.ACTION_MOVE,new Point[]{outside});expect(0,0,0,0);
            touch(MotionEvent.ACTION_MOVE,new Point[]{right});expect(1,0,0,0);
            touch(MotionEvent.ACTION_CANCEL,new Point[]{right});expect(0,0,0,0);
            pass("滑出方向键释放，滑回可恢复，取消不粘键");

            touch(MotionEvent.ACTION_DOWN,new Point[]{left});
            touch(MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{left,right});
            expect(0,0,0,0);
            touch(MotionEvent.ACTION_POINTER_UP,new Point[]{left,right});expect(1,0,0,0);
            touch(MotionEvent.ACTION_UP,new Point[]{right});expect(0,0,0,0);
            pass("相反方向同时按下中立、独立抬指正确");

            touch(MotionEvent.ACTION_DOWN,new Point[]{gas});
            Point pause=point("暂停比赛");
            touch(MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,pause});
            touch(MotionEvent.ACTION_POINTER_UP|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new Point[]{gas,pause});
            waitFor(() -> MainActivity.nativeState()==2,2000,"pause button");expect(0,0,0,0);
            touch(MotionEvent.ACTION_UP,new Point[]{gas});
            clickText("继续比赛");waitFor(() -> MainActivity.nativeState()==1,2000,"resume");expect(0,0,0,0);
            pass("按住油门时点击屏幕暂停，继续后无残留输入");

            touch(MotionEvent.ACTION_DOWN,new Point[]{gas});expect(0,1,0,0);
            getTargetContext().startActivity(new Intent(Intent.ACTION_MAIN)
                    .addCategory(Intent.CATEGORY_HOME).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            waitFor(() -> MainActivity.nativeState()==2,3000,"background pause");expect(0,0,0,0);
            getTargetContext().startActivity(new Intent(getTargetContext(),MainActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_SINGLE_TOP));
            waitFor(() -> activity.hasWindowFocus(),4000,"return focus");
            clickText("继续比赛");expect(0,0,0,0);pass("按住油门切后台自动暂停，返回后不粘油门");

            clickDescription("自动油门已关闭");expect(0,1,0,0);
            touch(MotionEvent.ACTION_DOWN,new Point[]{brake});expect(0,0,1,0);
            touch(MotionEvent.ACTION_UP,new Point[]{brake});expect(0,1,0,0);
            clickDescription("自动油门已开启");expect(0,0,0,0);
            pass("自动油门可切换，刹车仍优先");

            sendKeySync(new KeyEvent(KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_W));
            sendKeySync(new KeyEvent(KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_DPAD_RIGHT));expect(1,1,0,0);
            sendKeySync(new KeyEvent(KeyEvent.ACTION_UP,KeyEvent.KEYCODE_DPAD_RIGHT));
            sendKeySync(new KeyEvent(KeyEvent.ACTION_UP,KeyEvent.KEYCODE_W));expect(0,0,0,0);
            pass("键盘 W 与方向键可组合，焦点按钮不吞转向");

            onMain(() -> {
                int[][] sizes={{640,360},{800,360},{960,540}};
                for(int[] size:sizes){
                    int w=Math.round(size[0]*activity.getResources().getDisplayMetrics().density);
                    int h=Math.round(size[1]*activity.getResources().getDisplayMetrics().density);
                    RaceControlsView sample=new RaceControlsView(activity,new RaceControlsView.Listener(){
                        public void onControlsChanged(){} public void onPauseRequested(){}
                        public void onAutoThrottleChanged(boolean enabled){}
                    });
                    sample.measure(View.MeasureSpec.makeMeasureSpec(w,View.MeasureSpec.EXACTLY),View.MeasureSpec.makeMeasureSpec(h,View.MeasureSpec.EXACTLY));
                    sample.layout(0,0,w,h);
                    // onSizeChanged sets params; measure/layout again like the real parent.
                    sample.measure(View.MeasureSpec.makeMeasureSpec(w,View.MeasureSpec.EXACTLY),View.MeasureSpec.makeMeasureSpec(h,View.MeasureSpec.EXACTLY));sample.layout(0,0,w,h);
                    for(int i=0;i<sample.getChildCount();i++){
                        View child=sample.getChildAt(i);
                        check(child.getLeft()>=0 && child.getTop()>=0 && child.getRight()<=w && child.getBottom()<=h,
                                "control outside viewport: "+size[0]+"x"+size[1]+" child "+i+" "+child.getLeft()+","+child.getTop()+","+child.getRight()+","+child.getBottom());
                        if(child instanceof android.widget.Button)check(child.getHeight()/activity.getResources().getDisplayMetrics().density>=48,"button smaller than 48dp");
                    }
                }
            });pass("三种横屏尺寸控件在安全区内、触控高度至少 48dp");
            startRace("计时挑战","落日山谷");
            float[] first=new float[MainActivity.nativeMinimapCount()*2];MainActivity.nativeGetMinimap(first);
            startRace("计时挑战","盘山公路");
            float[] second=new float[MainActivity.nativeMinimapCount()*2];MainActivity.nativeGetMinimap(second);
            float difference=0;for(int i=0;i<Math.min(first.length,second.length);i++)difference+=Math.abs(first[i]-second[i]);
            check(difference>0.1f,"track choice did not change actual circuit");
            pass("切换赛道确实重新生成不同赛道");
            onMain(() -> {
                assertChinese(activity.getWindow().getDecorView());
                MainActivity.nativePause();refresh();assertChinese(activity.getWindow().getDecorView());
                try {
                    Method capture=MainActivity.class.getDeclaredMethod("captureResult");capture.setAccessible(true);capture.invoke(activity);
                    Method display=MainActivity.class.getDeclaredMethod("applyStateUi",int.class);display.setAccessible(true);display.invoke(activity,3);
                    assertChinese(activity.getWindow().getDecorView());
                } catch(Exception e){throw new AssertionError(e);}
            });pass("比赛操作、暂停与结算视图没有英文文案");
            result.putString("stream",results+"\nPASS: "+passed+" device scenarios\n");
            result.putInt("passed",passed);
            cleanup();finish(Activity.RESULT_OK,result);
        } catch(Throwable error) {
            result.putString("stream",results+"\nFAILED: "+android.util.Log.getStackTraceString(error));
            result.putString("failure",error.toString());
            try{cleanup();}catch(Throwable ignored){}
            finish(Activity.RESULT_CANCELED,result);
        }
    }
    private void cleanup() {
        onMain(() -> {MainActivity.nativeToMenu();refresh();});
        if(originalPrefs!=null){
            SharedPreferences.Editor edit=getTargetContext().getSharedPreferences("apex",0).edit().clear();
            for(Map.Entry<String,?> entry:originalPrefs.entrySet()){
                Object v=entry.getValue();String k=entry.getKey();
                if(v instanceof Boolean)edit.putBoolean(k,(Boolean)v);
                else if(v instanceof Integer)edit.putInt(k,(Integer)v);
                else if(v instanceof Long)edit.putLong(k,(Long)v);
                else if(v instanceof Float)edit.putFloat(k,(Float)v);
                else if(v instanceof String)edit.putString(k,(String)v);
            }
            edit.commit();
        }
    }
    private void startRace(String mode) { startRace(mode,"落日山谷"); }
    private void startRace(String mode,String trackName) {
        onMain(() -> {
            MainActivity.nativeToMenu();refresh();
            View choice=findText(mode);check(choice!=null,"mode missing");
            while(choice!=null && !choice.isClickable())choice=(View)choice.getParent();
            check(choice!=null,"mode not clickable");choice.performClick();
            View track=findText(trackName);while(!track.isClickable())track=(View)track.getParent();track.performClick();
            View start=findText("开始比赛");check(start!=null,"start missing");start.performClick();
        });
        waitFor(() -> MainActivity.nativeState()==1,2500,"race start");SystemClock.sleep(180);
    }
    private void refresh(){try{Method method=MainActivity.class.getDeclaredMethod("refreshState");method.setAccessible(true);method.invoke(activity);}catch(Exception e){throw new AssertionError(e);}}
    private interface Condition { boolean ok(); }
    private static void check(boolean condition,String message){if(!condition)throw new AssertionError(message);}
    private void waitFor(Condition condition,long millis,String label){long end=SystemClock.uptimeMillis()+millis;while(!condition.ok() && SystemClock.uptimeMillis()<end)SystemClock.sleep(30);check(condition.ok(),"timeout: "+label);}
    private void onMain(Runnable task){
        final Throwable[] failure={null};
        runOnMainSync(() -> {try{task.run();}catch(Throwable error){failure[0]=error;}});waitForIdleSync();
        if(failure[0]!=null)throw new AssertionError("UI test failure",failure[0]);
    }
    private View findView(View root,java.util.function.Predicate<View> predicate){if(predicate.test(root))return root;if(root instanceof ViewGroup){ViewGroup group=(ViewGroup)root;for(int i=0;i<group.getChildCount();i++){View found=findView(group.getChildAt(i),predicate);if(found!=null)return found;}}return null;}
    private View findText(String text){return findView(activity.getWindow().getDecorView(),v -> v instanceof TextView && ((TextView)v).getText().toString().equals(text) && v.isShown());}
    private View findDescription(String prefix){return findView(activity.getWindow().getDecorView(),v -> v.getContentDescription()!=null && v.getContentDescription().toString().startsWith(prefix) && v.isShown());}
    private void clickText(String text){onMain(() -> {View view=findText(text);check(view!=null,"missing text: "+text);view.performClick();});SystemClock.sleep(90);}
    private void clickDescription(String text){onMain(() -> {View view=findDescription(text);check(view!=null,"missing description: "+text);view.performClick();});SystemClock.sleep(90);}
    private float[] telemetry(){return MainActivity.nativeControlTelemetry();}
    private void expect(float steer,float throttle,float brake,float boost){SystemClock.sleep(70);float[] state=telemetry();float[] expected={steer,throttle,brake,boost};for(int i=0;i<4;i++)check(Math.abs(state[i]-expected[i])<0.01f,"control "+i+": expected "+expected[i]+", actual "+state[i]);}
    private static float angle(float value){while(value>Math.PI)value-=2*Math.PI;while(value<-Math.PI)value+=2*Math.PI;return value;}
    private void pass(String name){passed++;results.append("PASS ").append(passed).append(": ").append(name).append('\n');Bundle progress=new Bundle();progress.putString("stream",name+"\n");sendStatus(0,progress);}
    private static final class Point {final int id;final float x,y;Point(int id,float x,float y){this.id=id;this.x=x;this.y=y;}}
    private void assertChinese(View view) {
        if(view.isShown() && view instanceof TextView) {
            String text=((TextView)view).getText().toString();
            check(!text.matches(".*[A-Za-z].*"),"untranslated UI: "+text);
        }
        if(view instanceof ViewGroup)for(int i=0;i<((ViewGroup)view).getChildCount();i++)assertChinese(((ViewGroup)view).getChildAt(i));
    }
    private Point point(String label){
        final Point[] result={null};
        int id=label.startsWith("向左")?1:label.startsWith("向右")?2:label.startsWith("油门")?3:label.startsWith("刹车")?4:label.startsWith("氮气")?5:6;
        onMain(() -> {View view=findDescription(label);check(view!=null,"missing control "+label);int[] xy=new int[2];view.getLocationOnScreen(xy);result[0]=new Point(id,xy[0]+view.getWidth()*0.5f,xy[1]+view.getHeight()*0.5f);});return result[0];
    }
    private void touch(int action,Point[] points){
        if(action==MotionEvent.ACTION_DOWN)downTime=SystemClock.uptimeMillis();
        MotionEvent.PointerProperties[] properties=new MotionEvent.PointerProperties[points.length];
        MotionEvent.PointerCoords[] coordinates=new MotionEvent.PointerCoords[points.length];
        for(int i=0;i<points.length;i++){
            properties[i]=new MotionEvent.PointerProperties();properties[i].id=points[i].id;properties[i].toolType=MotionEvent.TOOL_TYPE_FINGER;
            coordinates[i]=new MotionEvent.PointerCoords();coordinates[i].x=points[i].x;coordinates[i].y=points[i].y;coordinates[i].pressure=1;coordinates[i].size=0.1f;
        }
        MotionEvent event=MotionEvent.obtain(downTime,SystemClock.uptimeMillis(),action,points.length,properties,coordinates,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0);
        if(action==MotionEvent.ACTION_CANCEL) {
            // This OEM refuses CANCEL injection; verify application dispatch explicitly.
            onMain(() -> activity.dispatchTouchEvent(event));
            MotionEvent up=MotionEvent.obtain(event);up.setAction(MotionEvent.ACTION_UP);
            sendPointerSync(up);up.recycle();
        }
        else sendPointerSync(event);
        event.recycle();SystemClock.sleep(35);
    }
}
