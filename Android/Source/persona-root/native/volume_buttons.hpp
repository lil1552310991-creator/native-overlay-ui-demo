#pragma once
#include <linux/input.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <cerrno>

// A short-lived subscription to dedicated physical side buttons, never a
// keyboard, touch screen or virtual input source. No grab, writes, or key log.
class VolumeButtons {
    std::vector<int> fds;
    static bool bit(const unsigned char* p,int n){return (p[n/8]>>(n%8))&1;}
public:
    ~VolumeButtons(){closeAll();}
    void closeAll(){for(auto fd:fds)::close(fd);fds.clear();}
    bool arm(){
        closeAll();bool up=false,down=false;
        namespace fs=std::filesystem;std::error_code ec;
        fs::directory_iterator end,it("/sys/class/input",ec);
        for(;!ec&&it!=end;it.increment(ec)){
            const auto p=it->path();const auto name=p.filename().string();
            if(!name.starts_with("event")||name.size()==5||name.find_first_not_of("0123456789",5)!=std::string::npos)continue;
            std::error_code e;auto device=fs::canonical(p/"device",e).string();
            if(e||!device.starts_with("/sys/devices/platform/"))continue;
            // Check the sysfs capabilities before opening a device. Side-button
            // groups have only low-numbered keys (power, wake, volume, home).
            std::ifstream caps(p/"device/capabilities/key");std::string word;bool any=false,valid=true;
            std::vector<uint64_t> words;
            while(caps>>word){try{words.push_back(std::stoull(word,nullptr,16));}catch(...){valid=false;break;}}
            for(size_t i=0;i<words.size();++i)for(int b=0;b<64;++b)if(words[words.size()-i-1]&(uint64_t(1)<<b)){
                const auto k=i*64+b;if(k==KEY_VOLUMEUP||k==KEY_VOLUMEDOWN)any=true;
                else if(k!=KEY_POWER&&k!=KEY_WAKEUP&&k!=KEY_SLEEP&&k!=KEY_RESTART&&k!=KEY_HOME)valid=false;
            }
            if(!any||!valid)continue;
            int fd=open((fs::path("/dev/input")/name).c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
            std::array<unsigned char,(KEY_MAX+8)/8> keys{},mask{};
            if(ioctl(fd,EVIOCGBIT(EV_KEY,keys.size()),keys.data())<0){::close(fd);continue;}
            mask[KEY_VOLUMEUP/8]|=1u<<(KEY_VOLUMEUP%8);mask[KEY_VOLUMEDOWN/8]|=1u<<(KEY_VOLUMEDOWN%8);
            input_mask m{EV_KEY,static_cast<__u32>(mask.size()),reinterpret_cast<uintptr_t>(mask.data())};
            if(ioctl(fd,EVIOCSMASK,&m)<0){::close(fd);continue;}
            up|=bit(keys.data(),KEY_VOLUMEUP);down|=bit(keys.data(),KEY_VOLUMEDOWN);fds.push_back(fd);
        }
        if(!up||!down){closeAll();return false;}return true;
    }
    bool wake(){
        for(auto fd:fds){input_event ev[8];for(int batch=0;batch<4;++batch){auto n=read(fd,ev,sizeof ev);
            if(n<0&&(errno==EAGAIN||errno==EINTR))break;
            if(n<=0)return true; // Loss of the wake channel must not strand the island.
            for(int i=0;i<int(n/sizeof(input_event));++i)if(ev[i].type==EV_KEY&&ev[i].value==1&&
                (ev[i].code==KEY_VOLUMEUP||ev[i].code==KEY_VOLUMEDOWN))return true;
        }}return false;
    }
};
