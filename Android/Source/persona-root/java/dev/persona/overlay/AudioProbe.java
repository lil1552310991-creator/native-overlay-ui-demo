package dev.persona.overlay;

import android.content.Context;
import android.media.MediaPlayer;
import android.os.Looper;
import java.io.File;

/** Device-side decoder smoke test. Prepares bundled tracks without starting playback. */
public final class AudioProbe {
    public static void main(String[] args) throws Exception {
        if (args.length != 1) throw new IllegalArgumentException("AudioProbe <assets-directory>");
        Class<?> runtime=Class.forName("dalvik.system.VMRuntime");Object vm=runtime.getDeclaredMethod("getRuntime").invoke(null);
        runtime.getDeclaredMethod("setHiddenApiExemptions",String[].class).invoke(vm,(Object)new String[]{"L"});
        Looper.prepareMainLooper();
        Class<?> activityThread=Class.forName("android.app.ActivityThread");
        Object at=activityThread.getDeclaredMethod("systemMain").invoke(null);
        Context system=(Context)activityThread.getDeclaredMethod("getSystemContext").invoke(at);
        android.view.Display display=system.getSystemService(android.hardware.display.DisplayManager.class).getDisplay(android.view.Display.DEFAULT_DISPLAY);
        Context context=system.createDisplayContext(display);
        System.out.println("AUDIO_PROBE_CONTEXT_READY display="+display.getDisplayId());
        File assets=new File(args[0]);
        boolean failed=false;
        for(int i=1;i<=5;i++){
            File file=new File(assets,"song-"+i+".mp3");MediaPlayer player=new MediaPlayer();
            PrivateFileDataSource source=null;
            try{
                player.setAudioAttributes(new android.media.AudioAttributes.Builder()
                    .setUsage(android.media.AudioAttributes.USAGE_MEDIA)
                    .setContentType(android.media.AudioAttributes.CONTENT_TYPE_MUSIC).build());
                source=new PrivateFileDataSource(file);player.setDataSource(source);System.out.println("AUDIO_PROBE_PREPARING track="+i+" bytes="+file.length());
                java.lang.reflect.Field initial=activityThread.getDeclaredField("mInitialApplication");initial.setAccessible(true);Object application=initial.get(at);
                initial.set(at,null);try{player.prepare();}finally{initial.set(at,application);}
                System.out.println("AUDIO_PROBE_OK track="+i+" duration_ms="+player.getDuration()+" state=prepared_not_started");
            }catch(Throwable e){failed=true;System.err.println("AUDIO_PROBE_FAIL track="+i+" "+e);e.printStackTrace(System.err);}
            finally{player.release();if(source!=null)try{source.close();}catch(Exception ignored){}}
        }
        if(failed)throw new IllegalStateException("one or more track decoder probes failed");
        System.out.println("AUDIO_PROBE_DONE tracks=5 playback_started=false");
    }
}
