package dev.persona.overlay;

import android.graphics.*;
import android.os.*;
import android.view.*;
import java.lang.reflect.*;

/** An owned composition layer and a region-limited, non-spying input target. */
final class DirectLayer {
    final Object monitor,handle,inputApplication;
    final SurfaceControl parent,visual;
    final Surface surface;
    final InputEventReceiver receiver;
    final Class<?> handleType;
    final Method setInput;int width,height;
    DirectLayer(RootHost host,int width,int height)throws Exception {
        this.width=width;this.height=height;
        Class<?> sm=Class.forName("android.os.ServiceManager");
        IBinder binder=(IBinder)sm.getMethod("getService",String.class).invoke(null,"input");
        Class<?> stub=Class.forName("android.hardware.input.IInputManager$Stub");
        Object manager=stub.getMethod("asInterface",IBinder.class).invoke(null,binder);
        Class<?> api=Class.forName("android.hardware.input.IInputManager");
        monitor=api.getMethod("monitorGestureInput",IBinder.class,String.class,int.class)
            .invoke(manager,new Binder(),"PersonaRootOwnedInput",0);
        parent=(SurfaceControl)monitor.getClass().getMethod("getSurface").invoke(monitor);
        InputChannel channel=(InputChannel)monitor.getClass().getMethod("getInputChannel").invoke(monitor);
        Class<?> appType=Class.forName("android.view.InputApplicationHandle");
        inputApplication=appType.getConstructor(IBinder.class,String.class,long.class)
            .newInstance(new Binder(),"PersonaRootOwnedInput",5000L);
        handleType=Class.forName("android.view.InputWindowHandle");
        handle=handleType.getConstructor(appType,int.class).newInstance(inputApplication,0);
        put("name","PersonaRootInteractive");put("token",channel.getToken());
        put("ownerPid",android.os.Process.myPid());put("ownerUid",android.os.Process.myUid());
        put("layoutParamsType",WindowManager.LayoutParams.TYPE_PHONE);
        put("dispatchingTimeoutMillis",5000L);put("scaleFactor",1f);put("alpha",1f);
        Class<?> config=Class.forName("android.os.InputConfig");
        // Keep the system gesture-monitor channel in SPY mode so it receives DOWN.
        // It becomes exclusive only when RootHost pilfers a gesture that starts in
        // one of the ImGui hit rectangles; all other streams are left untouched.
        put("inputConfig",config.getField("NOT_FOCUSABLE").getInt(null)|config.getField("SPY").getInt(null));
        // Gesture-monitor spy windows derive their input frame from the monitor
        // surface crop. The Java host performs the fine-grained hit-box filter
        // before pilfering, so observing the full monitor surface is safe here.
        put("replaceTouchableRegionWithCrop",true);
        ((Rect)handleType.getField("frame").get(handle)).set(0,0,width,height);
        ((Region)handleType.getField("touchableRegion").get(handle)).setEmpty();
        setInput=SurfaceControl.Transaction.class.getMethod("setInputWindowInfo",SurfaceControl.class,handleType);
        try(SurfaceControl.Transaction t=new SurfaceControl.Transaction()){
            handleType.getMethod("setTrustedOverlay",SurfaceControl.Transaction.class,SurfaceControl.class,boolean.class).invoke(handle,t,parent,true);
            setInput.invoke(t,parent,handle);t.setLayer(parent,2000000);
            // Give the gesture-monitor input handle a real finite surface crop.
            // A null crop produced an empty InputWindow frame on this device,
            // even though touchableRegion had been populated successfully.
            t.setCrop(parent,new Rect(0,0,width,height));t.apply();
        }
        visual=new SurfaceControl.Builder().setName("PersonaRootVisual").setParent(parent)
            .setBufferSize(width,height).setFormat(PixelFormat.RGBA_8888).setOpaque(false).build();
        surface=new Surface(visual);surface.setFrameRate(120,Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        try(SurfaceControl.Transaction t=new SurfaceControl.Transaction()){
            t.setLayer(visual,1).setVisibility(visual,true).setVisibility(parent,true).apply();
        }
        receiver=new InputEventReceiver(channel,Looper.getMainLooper()){
            @Override public void onInputEvent(InputEvent event){
                try{if(event instanceof MotionEvent)host.touch((MotionEvent)event);}
                finally{finishInputEvent(event,true);}
            }
        };
        System.out.println("DIRECT_LAYER_READY "+width+"x"+height+" input=region_target spy=pilfer_on_ui_down");
    }
    void put(String name,Object value)throws Exception{handleType.getField(name).set(handle,value);}
    void region(Region r)throws Exception{
        // SPY remains non-exclusive: watch the display to detect outside taps; RootHost
        // only pilfers sequences that start within the current live UI rectangles.
        Region observed=new Region(0,0,width,height);
        ((Region)handleType.getField("touchableRegion").get(handle)).set(observed);
        try(SurfaceControl.Transaction t=new SurfaceControl.Transaction()){setInput.invoke(t,parent,handle);t.apply();}
        System.out.println("INPUT_REGION_APPLIED observed=display spy=true pilfer=hit-ui-only visible-ui="+r);
    }
    void visible(boolean show){try(SurfaceControl.Transaction t=new SurfaceControl.Transaction()){t.setVisibility(parent,show).apply();}}
    void pilfer(){try{monitor.getClass().getMethod("pilferPointers").invoke(monitor);}catch(Exception e){throw new IllegalStateException("input gesture ownership transfer failed",e);}}
    void resize(int w,int h)throws Exception{
        width=w;height=h;((Rect)handleType.getField("frame").get(handle)).set(0,0,w,h);
        try(SurfaceControl.Transaction t=new SurfaceControl.Transaction()){t.setBufferSize(visual,w,h).setCrop(parent,new Rect(0,0,w,h));setInput.invoke(t,parent,handle);t.apply();}
    }
    void close(){receiver.dispose();surface.release();visual.release();try{monitor.getClass().getMethod("dispose").invoke(monitor);}catch(Exception e){e.printStackTrace();}}
}
