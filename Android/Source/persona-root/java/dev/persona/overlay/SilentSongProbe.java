package dev.persona.overlay;

import java.io.File;

/** Exercise the actual decoder and output stream, substituting silence only at the last write. */
public final class SilentSongProbe {
    public static void main(String[] args) throws Exception {
        File dir=new File(args[0]);System.load(new File(dir,"libpersona_song.so").getPath());
        for(int i=1;i<=5;i++){
            long s=SongOutput.open(new File(dir,"assets/song-"+i+".mp3").getPath(),15000);
            try{long head=SongOutput.frames(s);for(int b=0;b<88;b++)if(SongOutput.pump(s,1f,true)!=1024)throw new Exception("short song");
                long advanced=SongOutput.frames(s)-head;int peak=SongOutput.peak(s);
                System.out.println("SILENT_OUTPUT song="+i+" consumed="+advanced+" source_peak="+peak);
                if(advanced<44100||peak<100)throw new Exception("insufficient output progress");
            }finally{SongOutput.close(s);}
        }
    }
}
