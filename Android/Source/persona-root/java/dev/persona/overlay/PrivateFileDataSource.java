package dev.persona.overlay;

import android.media.MediaDataSource;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;

/** Serves a private bundle file to MediaPlayer without asking mediaserver to open its path. */
final class PrivateFileDataSource extends MediaDataSource {
    private final RandomAccessFile file;
    private final FileChannel channel;
    PrivateFileDataSource(File source) throws IOException {
        file=new RandomAccessFile(source,"r");channel=file.getChannel();
    }
    @Override public int readAt(long position,byte[] buffer,int offset,int size)throws IOException {
        if(position<0)throw new IOException("negative read position");
        if(size==0)return 0;
        return channel.read(ByteBuffer.wrap(buffer,offset,size),position);
    }
    @Override public long getSize()throws IOException{return channel.size();}
    @Override public void close()throws IOException{file.close();}
}
