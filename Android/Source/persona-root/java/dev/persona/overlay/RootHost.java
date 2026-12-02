package dev.persona.overlay;

import android.app.KeyguardManager;
import android.content.*;
import android.graphics.*;
import android.hardware.display.DisplayManager;
import android.os.*;
import android.util.*;
import android.view.*;
import java.io.*;
import java.lang.reflect.*;
import java.util.Arrays;

/** User-started Root UI. No package installation, system setting changes, or input injection. */
public final class RootHost {
    static native void nativeInit(RootHost host,String assets);
    static native void nativeRelease();
    static native void nativeResize(int w,int h);
    static native boolean nativeFrame(float hz,boolean stats);
    static native void nativeRectangles(int[] rects);
    static native void nativePresent(int slot,int x,int y,int w,int h);
    static native void nativeInput(int action,float x,float y,long age,float density);
    static native void nativeOutsideTap();
    static native void nativeMetrics(int pss,float cpu,int gpu,int thermal);
    static native void nativeDump(String path);
    static native void nativeStartClock(RootHost host);
    static native void nativeStopClock();
    Context context;Display display;DirectLayer layer;int width,height;boolean hidden;File directory;
    Handler ui,gl;HandlerThread render;SurfacePair pair=new SurfacePair();
    final int[] regions=new int[8],lastRegions=new int[8];final Region inputRegion=new Region();
    Object insetsListener;boolean rendering;volatile boolean ready,stopping;int finger=-1;float hz=60,density=1;
    SongOutput songs;boolean observingOutside,outsideMoved;float outsideX,outsideY;long outsideDownAt;int outsidePointer=-1;long ticks=0,lastMetric=0,lastCpu=0,lastGpuBusy=-1,lastGpuTotal=-1;
    long renderFrames=0;

    public static void main(String[] args)throws Exception {
        if(args.length!=1)throw new IllegalArgumentException("RootHost <bundle-directory>");
        Class<?> runtime=Class.forName("dalvik.system.VMRuntime");
        Object vm=runtime.getDeclaredMethod("getRuntime").invoke(null);
        runtime.getDeclaredMethod("setHiddenApiExemptions",String[].class).invoke(vm,(Object)new String[]{"L"});
        Looper.prepareMainLooper();
        Class<?> thread=Class.forName("android.app.ActivityThread");
        Object at=thread.getDeclaredMethod("systemMain").invoke(null);
        Context system=(Context)thread.getDeclaredMethod("getSystemContext").invoke(at);
        File dir=new File(args[0]).getCanonicalFile();
        System.load(new File(dir,"libpersona_root.so").getPath());
        System.load(new File(dir,"libpersona_song.so").getPath());
        try(FileWriter out=new FileWriter(new File(dir,"pid"))){out.write(Integer.toString(android.os.Process.myPid()));}
        RootHost host=new RootHost();host.directory=dir;host.start(system);
        System.out.println("ROOT_HOST uid="+android.os.Process.myUid()+" pid="+android.os.Process.myPid());
        Looper.loop();
    }
    void start(Context system)throws Exception {
        songs=new SongOutput(directory);
        ui=new Handler(Looper.getMainLooper());
        display=system.getSystemService(DisplayManager.class).getDisplay(Display.DEFAULT_DISPLAY);
        context=system.createDisplayContext(display);density=context.getResources().getDisplayMetrics().density;
        Point size=new Point();display.getRealSize(size);width=size.x;height=size.y;
        layer=new DirectLayer(this,width,height);
        render=new HandlerThread("PersonaRootGLES");render.start();gl=new Handler(render.getLooper());
        gl.post(()->safe(()->{pair.init();nativeInit(this,new File(directory,"assets").getPath());
            pair.replace(0,layer.surface);ready=true;nativeStartClock(this);
            System.out.println("NATIVE_READY renderer="+android.opengl.GLES30.glGetString(android.opengl.GLES30.GL_RENDERER));}));
        ui.postDelayed(watch,1000);
    }
    public void onVsync(long timestamp){if(!stopping)ui.post(()->pulse.doFrame(timestamp));}
    boolean insideOverlay(float x,float y){
        for(int i=0;i<8;i+=4)if(regions[i+2]>0&&x>=regions[i]&&y>=regions[i+1]&&x<regions[i]+regions[i+2]&&y<regions[i+1]+regions[i+3])return true;
        return false;
    }
    void touch(MotionEvent e){
        int action=e.getActionMasked();
        if(action==MotionEvent.ACTION_DOWN){
            finger=e.getPointerId(0);outsidePointer=finger;outsideX=e.getX();outsideY=e.getY();outsideDownAt=e.getEventTime();outsideMoved=false;
            int hit=-1;for(int i=0;i<8;i+=4)if(regions[i+2]>0&&e.getX()>=regions[i]&&e.getY()>=regions[i+1]&&e.getX()<regions[i]+regions[i+2]&&e.getY()<regions[i+1]+regions[i+3]){hit=i/4;break;}
            observingOutside=hit<0;
            if(observingOutside)return;
            layer.pilfer();System.out.println("TOUCH_CAPTURED x="+(int)e.getX()+" y="+(int)e.getY()+" target="+(hit==0?"menu":"island")+" bounds="+Arrays.toString(regions));
        }
        if(observingOutside){
            if(action==MotionEvent.ACTION_POINTER_DOWN){outsideMoved=true;return;}
            if(action==MotionEvent.ACTION_MOVE){float dx=e.getX()-outsideX,dy=e.getY()-outsideY;float slop=ViewConfiguration.get(context).getScaledTouchSlop();if(dx*dx+dy*dy>slop*slop)outsideMoved=true;return;}
            if(action==MotionEvent.ACTION_CANCEL){outsideMoved=true;observingOutside=false;finger=-1;return;}
            if(action==MotionEvent.ACTION_UP){long duration=e.getEventTime()-outsideDownAt;boolean tap=!outsideMoved&&duration<700&&finger==outsidePointer&&!insideOverlay(e.getX(),e.getY());
                if(tap)gl.post(()->{if(ready&&!stopping)nativeOutsideTap();});
                observingOutside=false;finger=-1;return;}
            return;
        }
        if(action==MotionEvent.ACTION_POINTER_DOWN){finger=-1;gl.post(()->{if(ready&&!stopping)nativeInput(MotionEvent.ACTION_CANCEL,0,0,0,density);});return;}
        if(action==MotionEvent.ACTION_POINTER_UP){if(e.getPointerId(e.getActionIndex())!=finger)return;action=MotionEvent.ACTION_UP;}
        int index=e.findPointerIndex(finger);if(index<0&&action!=MotionEvent.ACTION_CANCEL)return;
        final float x=index<0?0:e.getX(index),y=index<0?0:e.getY(index);final int k=action;final long age=e.getEventTime()-e.getDownTime();
        gl.post(()->{if(ready&&!stopping)nativeInput(k,x,y,age,density);});
        if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL)finger=-1;
    }
    interface Work{void run()throws Exception;}
    void safe(Work w){if(stopping)return;try{w.run();}catch(Throwable e){e.printStackTrace();ui.post(this::stop);}}
    final Choreographer.FrameCallback pulse=new Choreographer.FrameCallback(){public void doFrame(long timestamp){
        if(stopping)return;
        boolean locked=context.getSystemService(KeyguardManager.class).isKeyguardLocked();
        if(locked!=hidden){hidden=locked;layer.visible(!locked);if(locked){finger=-1;observingOutside=false;gl.post(()->{if(ready&&!stopping)nativeInput(MotionEvent.ACTION_CANCEL,0,0,0,density);});}}
        if(!locked&&!rendering&&ready){rendering=true;
            final int w=width,h=height;final float refresh=display.getRefreshRate();
            gl.post(()->{safe(()->{nativeResize(w,h);if(nativeFrame(refresh,true)){ui.post(RootHost.this::stop);return;}nativeRectangles(regions);
                pair.present(0,0,0);renderFrames++;
                if(!Arrays.equals(regions,lastRegions)){System.arraycopy(regions,0,lastRegions,0,8);int[] copy=regions.clone();ui.post(()->safe(()->updateRegion(copy)));}
            });ui.post(()->rendering=false);});
        }
    }};
    void updateRegion(int[] r)throws Exception {if(stopping)return;inputRegion.setEmpty();
        for(int i=0;i<8;i+=4)inputRegion.op(r[i],r[i+1],r[i]+r[i+2],r[i+1]+r[i+3],Region.Op.UNION);
        layer.region(inputRegion);if(ticks++<5)System.out.println("TOUCH_REGION "+Arrays.toString(r));
    }
    final Runnable watch=new Runnable(){public void run(){
        if(stopping)return;if(new File(directory,"stop").exists()){stop();return;}
        Point size=new Point();display.getRealSize(size);if(size.x!=width||size.y!=height){width=size.x;height=size.y;safe(()->layer.resize(width,height));}
        long t=SystemClock.elapsedRealtime(),cpu=android.os.Process.getElapsedCpuTime();
        Debug.MemoryInfo m=new Debug.MemoryInfo();Debug.getMemoryInfo(m);
        float percent=lastMetric==0?-1:100f*(cpu-lastCpu)/(t-lastMetric);lastMetric=t;lastCpu=cpu;
        nativeMetrics(m.getTotalPss(),percent,-1,-1);
        if(renderFrames>0)System.out.println("ALIVE frames="+renderFrames+" app_pss_kib="+m.getTotalPss()+" app_private_dirty_kib="+m.getTotalPrivateDirty()+" cpu_one_core_pct="+percent);
        ui.postDelayed(this,2000);
    }};
    int sampleGpuPercent(){
        String[][] pairs={{"/sys/class/kgsl/kgsl-3d0/gpubusy",""},{"/sys/class/kgsl/kgsl-3d0/devfreq/gpu/busy_time","/sys/class/kgsl/kgsl-3d0/devfreq/gpu/total_time"},{"/sys/class/kgsl/kgsl-3d0/devfreq/busy_time","/sys/class/kgsl/kgsl-3d0/devfreq/total_time"}};
        for(String[] pair:pairs)try{
            long busy,total;
            if(pair[1].isEmpty()){
                String[] v=new String(java.nio.file.Files.readAllBytes(new File(pair[0]).toPath())).trim().split("\\s+");
                if(v.length<2)continue;busy=Long.parseLong(v[0]);total=Long.parseLong(v[1]);
            }else{busy=Long.parseLong(new String(java.nio.file.Files.readAllBytes(new File(pair[0]).toPath())).trim());total=Long.parseLong(new String(java.nio.file.Files.readAllBytes(new File(pair[1]).toPath())).trim());}
            if(lastGpuBusy>=0&&total>lastGpuTotal){int value=(int)Math.max(0,Math.min(100,100*(busy-lastGpuBusy)/(total-lastGpuTotal)));lastGpuBusy=busy;lastGpuTotal=total;return value;}
            lastGpuBusy=busy;lastGpuTotal=total;
        }catch(Exception ignored){}
        return -1;
    }
    public Bitmap decodeBitmap(String path){BitmapFactory.Options o=new BitmapFactory.Options();o.inPremultiplied=false;o.inPreferredConfig=Bitmap.Config.ARGB_8888;return BitmapFactory.decodeFile(path,o);}
    public void audio(int op,int track,int ms,boolean resume,float gain){if(!stopping)songs.command(op,track,ms,resume,gain);}
    void stop(){if(stopping)return;stopping=true;System.out.println("STOP_REQUESTED");ui.removeCallbacks(watch);
        layer.close();songs.shutdown();
        gl.post(()->{try{nativeStopClock();if(ready){pair.current(pair.idle);nativeDump(new File(directory,"frames.csv").getPath());nativeRelease();}pair.close();}catch(Throwable e){e.printStackTrace();}finally{System.exit(0);}});
    }
}
