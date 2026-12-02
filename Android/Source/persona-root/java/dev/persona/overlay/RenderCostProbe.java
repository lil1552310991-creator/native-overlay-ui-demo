package dev.persona.overlay;

import android.opengl.EGLSurface;
import android.opengl.GLES30;
import android.os.Debug;
import android.os.Looper;
import java.io.File;
import java.util.Arrays;
import static android.opengl.EGL14.*;

/** Fixed-size headless scene. No input channel, window, screenshot or audio playback. */
public final class RenderCostProbe {
    public static void main(String[] args)throws Exception{
        File b=new File(args[0]);boolean legacy="legacy".equals(args[1]);
        Looper.prepare();System.load(new File(b,"libpersona_root.so").getPath());
        SurfacePair pair=new SurfacePair();pair.init();
        int w=1080,h=2376;EGLSurface target=eglCreatePbufferSurface(pair.d,pair.config,new int[]{EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE},0);
        SurfacePair.require(target!=EGL_NO_SURFACE);
        RootHost host=new RootHost();host.stopping=true; // suppress mock volume commands
        RootHost.nativeInit(host,new File(b,"assets").getPath());RootHost.nativeResize(w,h);
        int[] rects=new int[8];long[] samples=new long[240];long epoch=System.nanoTime();
        for(int i=0;i<360;i++){
            long t=Debug.threadCpuTimeNanos();if(legacy)pair.current(pair.idle);
            RootHost.nativeFrame(120,false);RootHost.nativeRectangles(rects);pair.current(target);
            RootHost.nativePresent(-1,0,0,w,h);GLES30.glFinish();
            if(i>=120)samples[i-120]=Debug.threadCpuTimeNanos()-t;
            java.util.concurrent.locks.LockSupport.parkNanos(epoch+(i+1)*8333333L-System.nanoTime());
        }
        Arrays.sort(samples);System.out.println("COST mode="+args[1]+" frames="+samples.length+" cpu_p50_us="+samples[120]/1000+" cpu_p95_us="+samples[227]/1000+" elapsed_ms="+(System.nanoTime()-epoch)/1000000);
        Debug.MemoryInfo mem=new Debug.MemoryInfo();Debug.getMemoryInfo(mem);
        System.out.println("MEMORY pss_kib="+mem.getTotalPss()+" private_dirty_kib="+mem.getTotalPrivateDirty());
        RootHost.nativeRelease();pair.current(pair.idle);eglDestroySurface(pair.d,target);pair.close();
    }
}
