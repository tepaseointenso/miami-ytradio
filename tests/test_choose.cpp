/* Choosing a song while YouTube is slow: the player (src/main.cpp) must start the new song without waiting for the
   fetches it no longer needs. YouTube, the decoder and the game are stand-ins. Run: tests/test_choose.sh */
#define main radio_main_unused
#ifndef MAIN_CPP
#define MAIN_CPP "../src/main.cpp"
#endif
#include MAIN_CPP
#undef main
static std::mutex tm_;static std::string playing_;static std::atomic<int> peak_{0};
Song source_song(const Track &t,const std::atomic<unsigned>&g,unsigned want){
 Song s;s.track=t;int p=fetching_.load();if(p>peak_)peak_=p;
 int ms=t.id=="fast"?100:8000;                               /* "slow": one unanswered request, which can't be cut short */
 std::this_thread::sleep_for(std::chrono::milliseconds(ms));
 if(g.load()==want)s.bytes={1};return s;}
std::vector<Track> source_related(const std::string&,bool){return {};}
std::string source_id(const std::string&v,const std::string&){return v;}
bool decode_audio(const std::vector<unsigned char>&,const PcmSink&sink,std::string&,double,double*){int16_t b[512]={};for(;;)if(!sink(b,256))return false;}
bool decode_audio(int64_t,const ByteReader&,const PcmSink&,std::string&,double,double*){return false;}
int64_t remote_size(Remote&){return 0;}int remote_read(Remote&,int64_t,uint8_t*,int){return -1;}
NetCheck net_check(){return {};}
extern "C"{int radio_pcm_push(const int16_t*,size_t n){{std::lock_guard<std::mutex> l(tm_);playing_=title_;}wait_ms(5);return (int)n;}
void radio_pcm_flush(void){}void radio_volume(int){}int radio_heard(void){return 0;}void radio_volume_shown(int){}void radio_shuffle_shown(int){}void radio_notify(const char*){}
void radio_station_name(const char*){}void radio_track_title(const char*,const char*){}void radio_track_preview(const char*,const char*){}
volatile int ui_game_es=0;}
static double until(const char*what,int ms){auto t=steady_ms();while(steady_ms()-t<ms){{std::lock_guard<std::mutex> l(tm_);if(playing_==what)return (double)(steady_ms()-t);}wait_ms(5);}return -1;}
int main(){
 queue_={{"slow1","slow1",""},{"fast","fast",""},{"slow2","slow2",""},{"slow3","slow3",""}};index_=0;stopped_=false;endless_=false;
 std::thread(player).detach();wait_ms(300);int bad=0;
 action("play",1);double a=until("fast",3000);printf("chosen while another was loading: %.0f ms\n",a);bad+=a<0;
 wait_ms(200);action("play",3);wait_ms(200);action("play",1);{std::lock_guard<std::mutex> l(tm_);playing_.clear();}
 double b=until("fast",3000);printf("chosen again with the next one still loading: %.0f ms\n",b);bad+=b<0;
 for(int i=0;i<30;i++){action("play",i%2?3:2);wait_ms(30);}action("play",1);{std::lock_guard<std::mutex> l(tm_);playing_.clear();}
 double c=until("fast",20000);printf("after 30 choices in a second: %.0f ms, fetches at once at most %d\n",c,peak_.load());bad+=c<0||peak_>kFetchMax;
 /* a song still loading after a GTA station: its own times (none yet), not the station's */
 {std::lock_guard<std::mutex> l(mutex_);play_frames_=5972ull*48000;length_s_=16959;}
 action("play",0);wait_ms(200);{std::lock_guard<std::mutex> l(mutex_);bool ok=pos_s_locked()==0&&len_s_locked()==0;printf("times while the next one loads: %u / %u\n",pos_s_locked(),len_s_locked());bad+=!ok;}
 action("play",1);wait_ms(700);{std::lock_guard<std::mutex> l(mutex_);bool ok=play_id_=="fast"&&pos_s_locked()<60;printf("times once it plays: %u\n",pos_s_locked());bad+=!ok;}
 puts(bad?"FAILED":"choose: all passed");fflush(stdout);_exit(bad);}
