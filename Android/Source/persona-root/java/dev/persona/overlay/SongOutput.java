package dev.persona.overlay;

import android.os.Handler;
import android.os.HandlerThread;
import java.io.File;
import java.io.IOException;

final class SongOutput {
    static native long open(String file, int ms) throws IOException;
    static native int pump(long session,float gain,boolean silent) throws IOException;
    static native long frames(long session);
    static native int peak(long session);
    static native void close(long session);

    private final File assets;
    private final HandlerThread thread=new HandlerThread("PersonaSong");
    private final Handler handler;
    private long session,submitted;
    private float gain;
    SongOutput(File dir){assets=new File(dir,"assets");thread.start();handler=new Handler(thread.getLooper());}
    private void reset(){handler.removeCallbacks(feed);if(session!=0)close(session);session=0;submitted=0;}
    void shutdown(){handler.post(()->{reset();thread.quitSafely();});}
    void command(int op,int track,int ms,boolean resume,float volume){handler.post(()->{
        if(op==4){gain=volume;return;}
        reset(); if(op!=1 && !(op==3 && resume))return;
        gain=volume;
        try{session=open(new File(assets,"song-"+(track+1)+".mp3").getPath(),ms);
            System.out.println("PCM_START track="+track+" ms="+ms);handler.post(feed);
        }catch(IOException ex){System.err.println("PCM_OPEN_FAILED "+ex);}
    });}
    private final Runnable feed=new Runnable(){public void run(){if(session==0)return;
        try{int n=pump(session,gain,false);if(n==0){reset();return;}
            long before=submitted;submitted+=n;
            if(before/88200!=submitted/88200 && submitted<=441000)
                System.out.println("PCM_OUTPUT consumed="+frames(session)+" peak="+peak(session)+" gain="+gain);
            handler.post(this);
        }catch(IOException ex){System.err.println("PCM_WRITE_FAILED "+ex);reset();}
    }};
}
