package dev.persona.overlay;

import android.opengl.*;
import android.view.Surface;
import static android.opengl.EGL14.*;

// One render thread/context for both windows, so their fonts and layer textures are shared.
final class SurfacePair {
    EGLDisplay d=EGL_NO_DISPLAY;
    EGLContext ctx=EGL_NO_CONTEXT;
    EGLConfig config;
    EGLSurface idle=EGL_NO_SURFACE;
    final EGLSurface[] window={EGL_NO_SURFACE,EGL_NO_SURFACE};
    static void require(boolean ok){if(!ok)throw new IllegalStateException("EGL 0x"+Integer.toHexString(eglGetError()));}
    void init(){
        d=eglGetDisplay(EGL_DEFAULT_DISPLAY);int[] t=new int[1];require(eglInitialize(d,t,0,t,0));
        for(int ms:new int[]{4,0}){
            int[] attr={EGL_SURFACE_TYPE,EGL_WINDOW_BIT|EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_SAMPLES,ms,EGL_NONE};
            EGLConfig[] c=new EGLConfig[1];require(eglChooseConfig(d,attr,0,c,0,1,t,0));if(t[0]>0){config=c[0];break;}
        }
        if(config==null)throw new IllegalStateException("No RGBA ES3 config");
        ctx=eglCreateContext(d,config,EGL_NO_CONTEXT,new int[]{EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE},0);
        idle=eglCreatePbufferSurface(d,config,new int[]{EGL_WIDTH,1,EGL_HEIGHT,1,EGL_NONE},0);current(idle);
    }
    private EGLSurface bound=EGL_NO_SURFACE;
    void current(EGLSurface s){if(bound!=s){require(eglMakeCurrent(d,s,s,ctx));bound=s;}}
    void replace(int id,Surface s){
        current(idle);if(window[id]!=EGL_NO_SURFACE)eglDestroySurface(d,window[id]);window[id]=EGL_NO_SURFACE;
        if(s!=null){window[id]=eglCreateWindowSurface(d,config,s,new int[]{EGL_NONE},0);require(window[id]!=EGL_NO_SURFACE);}
    }
    final int[] size=new int[1];
    void present(int id,int x,int y){
        EGLSurface s=window[id];if(s==EGL_NO_SURFACE)return;current(s);
        require(eglQuerySurface(d,s,EGL_WIDTH,size,0));int width=size[0];require(eglQuerySurface(d,s,EGL_HEIGHT,size,0));
        RootHost.nativePresent(-1,x,y,width,size[0]);
        if(!eglSwapBuffers(d,s)){int e=eglGetError();if(e==EGL_BAD_SURFACE||e==EGL_BAD_NATIVE_WINDOW){replace(id,null);return;}throw new IllegalStateException("swap: "+e);}
    }
    void close(){if(d==EGL_NO_DISPLAY)return;eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        for(EGLSurface s:window)if(s!=EGL_NO_SURFACE)eglDestroySurface(d,s);if(idle!=EGL_NO_SURFACE)eglDestroySurface(d,idle);
        if(ctx!=EGL_NO_CONTEXT)eglDestroyContext(d,ctx);eglTerminate(d);eglReleaseThread();}
}

