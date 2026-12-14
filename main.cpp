#include <iostream>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <dirent.h>
#include <pwd.h>
#include <grp.h>
#include <signal.h>
#include <termios.h>
#include <time.h>
#include <limits.h>
#include <libgen.h>
#include <ctype.h>
#include <sys/file.h>

using namespace std;

#define MAX_LINE 4096
#define MAX_ARGS 256
#define MAX_CMDS 128
#define MAX_HISTORY 20
#define MAX_MATCH 256
#define MAX_JOBS 128
#define HISTORY_FILE ".shell_history"

off_t shell_home_dev;
ino_t shell_home_ino;
char shell_home[PATH_MAX];
char previous_dir[PATH_MAX];
char history[MAX_HISTORY][MAX_LINE];
char history_file[PATH_MAX];
int history_count=0;
int history_pos=-1;

pid_t shell_pid;
pid_t foreground_pid=-1;
pid_t foreground_pgid=-1;
int foreground_running=0;
volatile sig_atomic_t sigchld_received=0;
volatile sig_atomic_t sigint_no_foreground=0;
volatile sig_atomic_t sigtstp_no_foreground=0;

struct CompletedJob{
    pid_t pid;
    int status;
};
CompletedJob completed_jobs[MAX_JOBS];
volatile sig_atomic_t completed_count=0;

struct Job{
    pid_t pid;
    char command[MAX_LINE];
    int used;
};

Job jobs[MAX_JOBS];

void trim(char *s){
    int i=0;
    int j=(int)strlen(s)-1;
    while(s[i]==' ' || s[i]=='\t' || s[i]=='\n' || s[i]=='\r') i++;
    while(j>=i && (s[j]==' ' || s[j]=='\t' || s[j]=='\n' || s[j]=='\r')) j--;
    if(i>0) memmove(s,s+i,j-i+1);
    s[j-i+1]='\0';
}

void add_history(char *s){
    char temp[MAX_LINE];
    strncpy(temp,s,MAX_LINE-1);
    temp[MAX_LINE-1]='\0';
    trim(temp);
    if(strlen(temp)==0) return;

    int fd=open(history_file,O_RDWR|O_CREAT,0644);
    if(fd==-1) return;
    if(flock(fd,LOCK_EX)==-1){ close(fd); return; }

    FILE *fp=fdopen(dup(fd),"r");
    char current[MAX_HISTORY][MAX_LINE];
    int count=0;
    char line[MAX_LINE];
    if(fp!=NULL){
        while(fgets(line,sizeof(line),fp)!=NULL){
            line[strcspn(line,"\n")]='\0';
            if(strlen(line)==0) continue;
            if(count<MAX_HISTORY) strcpy(current[count++],line);
            else{
                for(int i=1;i<MAX_HISTORY;i++) strcpy(current[i-1],current[i]);
                strcpy(current[MAX_HISTORY-1],line);
            }
        }
        fclose(fp);
    }

    if(count<MAX_HISTORY) strcpy(current[count++],temp);
    else{
        for(int i=1;i<MAX_HISTORY;i++) strcpy(current[i-1],current[i]);
        strcpy(current[MAX_HISTORY-1],temp);
    }

    if(ftruncate(fd,0)==0 && lseek(fd,0,SEEK_SET)>=0){
        FILE *wf=fdopen(dup(fd),"w");
        if(wf!=NULL){
            for(int i=0;i<count;i++) fprintf(wf,"%s\n",current[i]);
            fflush(wf);
            fsync(fileno(wf));
            fclose(wf);
        }
    }
    flock(fd,LOCK_UN);
    close(fd);

    history_count=count;
    for(int i=0;i<count;i++) strcpy(history[i],current[i]);
}

void load_history(){
    int fd=open(history_file,O_RDONLY);
    if(fd==-1) return;
    if(flock(fd,LOCK_SH)==-1){ close(fd); return; }
    FILE *fp=fdopen(dup(fd),"r");
    if(fp==NULL){ flock(fd,LOCK_UN); close(fd); return; }
    char line[MAX_LINE];
    while(fgets(line,sizeof(line),fp)!=NULL){
        line[strcspn(line,"\n")]='\0';
        if(strlen(line)==0) continue;
        if(history_count<MAX_HISTORY) strcpy(history[history_count++],line);
        else{
            for(int i=1;i<MAX_HISTORY;i++) strcpy(history[i-1],history[i]);
            strcpy(history[MAX_HISTORY-1],line);
        }
    }
    fclose(fp);
    flock(fd,LOCK_UN);
    close(fd);
}

void add_job(pid_t pid,const char *cmd){
    for(int i=0;i<MAX_JOBS;i++){
        if(!jobs[i].used){
            jobs[i].used=1;
            jobs[i].pid=pid;
            strncpy(jobs[i].command,cmd,MAX_LINE-1);
            jobs[i].command[MAX_LINE-1]='\0';
            return;
        }
    }
}

void remove_job(pid_t pid){
    for(int i=0;i<MAX_JOBS;i++) if(jobs[i].used && jobs[i].pid==pid) jobs[i].used=0;
}

void reap_background(){
    sigchld_received=0;
    int local_count=completed_count;
    for(int i=0;i<local_count;i++){
        pid_t pid=completed_jobs[i].pid;
        int status=completed_jobs[i].status;
        for(int j=0;j<MAX_JOBS;j++){
            if(jobs[j].used && jobs[j].pid==pid){
                if(WIFEXITED(status)) cout<<"\n"<<jobs[j].pid<<" exited with status "<<WEXITSTATUS(status)<<"\n";
                else if(WIFSIGNALED(status)) cout<<"\n"<<jobs[j].pid<<" terminated by signal "<<WTERMSIG(status)<<"\n";
                remove_job(pid);
                break;
            }
        }
    }
    completed_count=0;
    if(foreground_pgid<=0){
        int status;
        while(waitpid(-1,&status,WNOHANG)>0){}
    }
}

void sigchld_handler(int sig){
    (void)sig;
    sigchld_received=1;
    while(foreground_pgid<=0){
        int status;
        pid_t p=waitpid(-1,&status,WNOHANG);
        if(p<=0) break;
        if(completed_count<MAX_JOBS){
            completed_jobs[completed_count].pid=p;
            completed_jobs[completed_count].status=status;
            completed_count++;
        }
    }
}

void sigint_handler(int sig){
    (void)sig;
    if(foreground_pgid>0) kill(-foreground_pgid,SIGINT);
    else sigint_no_foreground=1;
}

void sigtstp_handler(int sig){
    (void)sig;
    if(foreground_pgid>0) kill(-foreground_pgid,SIGTSTP);
    else sigtstp_no_foreground=1;
}

void install_signals(){
    struct sigaction sa;
    memset(&sa,0,sizeof(sa));
    sa.sa_handler=sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags=SA_RESTART;
    sigaction(SIGCHLD,&sa,NULL);

    memset(&sa,0,sizeof(sa));
    sa.sa_handler=sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags=0;
    sigaction(SIGINT,&sa,NULL);

    memset(&sa,0,sizeof(sa));
    sa.sa_handler=sigtstp_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags=0;
    sigaction(SIGTSTP,&sa,NULL);

    signal(SIGQUIT,SIG_IGN);
    signal(SIGTTIN,SIG_IGN);
    signal(SIGTTOU,SIG_IGN);
}

void block_sigchld(){
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set,SIGCHLD);
    sigprocmask(SIG_BLOCK,&set,NULL);
}

void unblock_sigchld(){
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set,SIGCHLD);
    sigprocmask(SIG_UNBLOCK,&set,NULL);
}

void get_prompt(char *prompt){
    char user[256];
    char host[256];
    char cwd[PATH_MAX];
    struct passwd *pw=getpwuid(getuid());
    if(pw!=NULL) strcpy(user,pw->pw_name);
    else strcpy(user,"user");
    if(gethostname(host,sizeof(host))==-1) strcpy(host,"system");
    if(getcwd(cwd,sizeof(cwd))==NULL) strcpy(cwd,"?");
    char display[PATH_MAX];
    if(strcmp(cwd,shell_home)==0) strcpy(display,"~");
    else if(strncmp(cwd,shell_home,strlen(shell_home))==0 && cwd[strlen(shell_home)]=='/'){
        snprintf(display,sizeof(display),"~%s",cwd+strlen(shell_home));
    }else strcpy(display,cwd);
    snprintf(prompt,MAX_LINE,"<%s@%s:",user,host);
    strncat(prompt,display,MAX_LINE-strlen(prompt)-1);
    strncat(prompt,"> ",MAX_LINE-strlen(prompt)-1);
}

void print_prompt(){
    char prompt[MAX_LINE];
    get_prompt(prompt);
    cout<<prompt;
    cout.flush();
}

int tokenize(char *s,char *args[]){
    int n=0;
    char *p=strtok(s," \t\n\r");
    while(p!=NULL && n<MAX_ARGS-1){
        args[n++]=p;
        p=strtok(NULL," \t\n\r");
    }
    args[n]=NULL;
    return n;
}

void print_pwd(){
    char cwd[PATH_MAX];
    if(getcwd(cwd,sizeof(cwd))==NULL) perror("pwd");
    else cout<<cwd<<endl;
}

int builtin_cd(char *args[],int n){
    if(n>2){
        cout<<"Invalid arguments"<<endl;
        return 1;
    }
    char cwd[PATH_MAX];
    if(getcwd(cwd,sizeof(cwd))==NULL){ perror("cd"); return 1; }
    char target[PATH_MAX];
    if(n==1) strcpy(target,shell_home);
    else if(strcmp(args[1],"~")==0) strcpy(target,shell_home);
    else if(strcmp(args[1],"-")==0){
        if(strlen(previous_dir)==0){
            cout<<"No previous directory"<<endl;
            return 1;
        }
        strcpy(target,previous_dir);
    }else strcpy(target,args[1]);
    if(chdir(target)==-1){ perror("cd"); return 1; }
    strcpy(previous_dir,cwd);
    if(n==2 && strcmp(args[1],"-")==0){
        char now[PATH_MAX];
        if(getcwd(now,sizeof(now))!=NULL) cout<<now<<endl;
    }
    return 0;
}

void mode_string(mode_t m,char *s){
    s[0]=S_ISDIR(m)?'d':S_ISLNK(m)?'l':S_ISCHR(m)?'c':S_ISBLK(m)?'b':S_ISFIFO(m)?'p':S_ISSOCK(m)?'s':'-';
    s[1]=(m&S_IRUSR)?'r':'-'; s[2]=(m&S_IWUSR)?'w':'-'; s[3]=(m&S_IXUSR)?'x':'-';
    s[4]=(m&S_IRGRP)?'r':'-'; s[5]=(m&S_IWGRP)?'w':'-'; s[6]=(m&S_IXGRP)?'x':'-';
    s[7]=(m&S_IROTH)?'r':'-'; s[8]=(m&S_IWOTH)?'w':'-'; s[9]=(m&S_IXOTH)?'x':'-'; s[10]='\0';
}

int compare_names(const void *a,const void *b){
    const char *x=(const char *)a;
    const char *y=(const char *)b;
    return strcmp(x,y);
}

void ls_one(const char *path,const char *name,int longflag){
    char full[PATH_MAX];
    if(name[0]=='/') strcpy(full,name);
    else if(strlen(path)==0) strcpy(full,name);
    else if(strcmp(path,".")==0) snprintf(full,sizeof(full),"./%s",name);
    else if(strcmp(path,"/")==0) snprintf(full,sizeof(full),"/%s",name);
    else snprintf(full,sizeof(full),"%s/%s",path,name);
    struct stat st;
    if(lstat(full,&st)==-1) return;
    char display[PATH_MAX];
    if(name[0]=='/'){
        const char *q=strrchr(name,'/');
        if(q!=NULL && q[1]!='\0') strcpy(display,q+1); else strcpy(display,name);
    }else strcpy(display,name);
    if(!longflag){ cout<<display<<endl; return; }
    char mode[16]; mode_string(st.st_mode,mode);
    struct passwd *pw=getpwuid(st.st_uid);
    struct group *gr=getgrgid(st.st_gid);
    char timebuf[64];
    struct tm *tmv=localtime(&st.st_mtime);
    if(tmv!=NULL){
        time_t now=time(NULL);
        if(st.st_mtime > now + 60*60 || now-st.st_mtime > 60*60*24*182)
            strftime(timebuf,sizeof(timebuf),"%b %e  %Y",tmv);
        else
            strftime(timebuf,sizeof(timebuf),"%b %e %H:%M",tmv);
    }else strcpy(timebuf,"???");
    cout<<mode<<" "<<st.st_nlink<<" "<<(pw?pw->pw_name:"?")<<" "<<(gr?gr->gr_name:"?")<<" "<<st.st_size<<" "<<timebuf<<" "<<display;
    if(S_ISLNK(st.st_mode)){
        char target[PATH_MAX];
        ssize_t k=readlink(full,target,PATH_MAX-1);
        if(k>0){ target[k]='\0'; cout<<" -> "<<target; }
    }
    cout<<endl;
}
void make_path(char *out,const char *dir,const char *name){
    out[0]='\0';
    if(strcmp(dir,"/")==0){
        strncpy(out,"/",PATH_MAX-1);
        out[PATH_MAX-1]='\0';
        strncat(out,name,PATH_MAX-strlen(out)-1);
    }else{
        strncpy(out,dir,PATH_MAX-1);
        out[PATH_MAX-1]='\0';
        if(strlen(out)>0 && out[strlen(out)-1]!='/') strncat(out,"/",PATH_MAX-strlen(out)-1);
        strncat(out,name,PATH_MAX-strlen(out)-1);
    }
}

void ls_directory(const char *dir,int aflag,int lflag){
    DIR *dp=opendir(dir);
    if(dp==NULL){ perror("ls"); return; }
    char names[MAX_MATCH][PATH_MAX];
    int count=0;
    struct dirent *ent;
    while((ent=readdir(dp))!=NULL){
        if(!aflag && ent->d_name[0]=='.') continue;
        if(count<MAX_MATCH){
            strncpy(names[count],ent->d_name,PATH_MAX-1);
            names[count][PATH_MAX-1]='\0';
            count++;
        }
    }
    closedir(dp);
    qsort(names,count,sizeof(names[0]),compare_names);
    if(lflag){
        long long total=0;
        for(int i=0;i<count;i++){
            char full[PATH_MAX];
            make_path(full,dir,names[i]);
            struct stat st;
            if(lstat(full,&st)==0) total+=st.st_blocks;
        }
        cout<<"total "<<((total+1)/2)<<endl;
    }
    for(int i=0;i<count;i++) ls_one(dir,names[i],lflag);
}
int builtin_ls(char *args[],int n){
    int aflag=0,lflag=0;
    char paths[MAX_ARGS][PATH_MAX];
    int pc=0;
    for(int i=1;i<n;i++){
        if(args[i][0]=='-' && args[i][1]!='\0'){
            for(int j=1;args[i][j]!='\0';j++){
                if(args[i][j]=='a') aflag=1;
                else if(args[i][j]=='l') lflag=1;
                else{ cout<<"Invalid option -- "<<args[i][j]<<endl; return 1; }
            }
        }else{
            if(pc<MAX_ARGS) strncpy(paths[pc++],args[i],PATH_MAX-1),paths[pc-1][PATH_MAX-1]='\0';
        }
    }
    if(pc==0){ strcpy(paths[pc++],"."); }
    int printed_dir=0;
    for(int i=0;i<pc;i++){
        if(strcmp(paths[i],"~")==0) strcpy(paths[i],shell_home);
        else if(paths[i][0]=='~' && paths[i][1]=='/') {
            char temp[PATH_MAX];
            snprintf(temp,sizeof(temp),"%s%s",shell_home,paths[i]+1);
            strcpy(paths[i],temp);
        }
        struct stat st;
        if(lstat(paths[i],&st)==-1){ perror("ls"); continue; }
        if(S_ISDIR(st.st_mode)){
            // When multiple operands are supplied, label each directory
            // listing just like normal ls does.
            if(pc>1){
                if(printed_dir) cout<<endl;
                cout<<paths[i]<<":"<<endl;
                printed_dir=1;
            }
            ls_directory(paths[i],aflag,lflag);
        }else ls_one("",paths[i],lflag);
    }
    return 0;
}

int builtin_echo(char *args[],int n){
    for(int i=1;i<n;i++){
        if(i>1) cout<<" ";
        cout<<args[i];
    }
    cout<<endl;
    return 0;
}

void get_exe_path(pid_t pid,char *out){
    char path[PATH_MAX];
    snprintf(path,sizeof(path),"/proc/%d/exe",pid);
    ssize_t n=readlink(path,out,PATH_MAX-1);
    if(n==-1){ strcpy(out,"Unknown"); return; }
    out[n]='\0';
    if(strncmp(out,shell_home,strlen(shell_home))==0){
        char temp[PATH_MAX];
        snprintf(temp,sizeof(temp),"~%s",out+strlen(shell_home));
        strcpy(out,temp);
    }
}

int builtin_pinfo(char *args[],int n){
    if(n>2){ cout<<"Invalid arguments"<<endl; return 1; }
    pid_t pid=(n==2)?atoi(args[1]):getpid();
    if(pid<=0){ cout<<"Invalid PID"<<endl; return 1; }
    char path[PATH_MAX];
    snprintf(path,sizeof(path),"/proc/%d/status",pid);
    FILE *fp=fopen(path,"r");
    if(fp==NULL){ perror("pinfo"); return 1; }
    char line[512];
    char status[32]="";
    char memory[64]="";
    while(fgets(line,sizeof(line),fp)!=NULL){
        if(strncmp(line,"State:",6)==0){
            char *p=strchr(line,'\t');
            if(p!=NULL){
                p++;
                int k=0;
                while(*p && !isspace((unsigned char)*p) && k<30) status[k++]=*p++;
                status[k]='\0';
            }
        }else if(strncmp(line,"VmSize:",7)==0){
            char *p=line+7;
            while(*p && isspace((unsigned char)*p)) p++;
            int k=0;
            while(*p && !isspace((unsigned char)*p) && k<60) memory[k++]=*p++;
            memory[k]='\0';
        }
    }
    fclose(fp);
    if(strlen(status)==0) strcpy(status,"?");
    char statpath[PATH_MAX];
    snprintf(statpath,sizeof(statpath),"/proc/%d/stat",pid);
    FILE *sf=fopen(statpath,"r");
    if(sf!=NULL){
        char statline[4096];
        if(fgets(statline,sizeof(statline),sf)!=NULL){
            char *q=strrchr(statline,')');
            if(q!=NULL){
                char state2;
                long ppid2,pgrp2,session2,tty2,tpgid2;
                if(sscanf(q+2,"%c %ld %ld %ld %ld %ld",&state2,&ppid2,&pgrp2,&session2,&tty2,&tpgid2)==6){
                    if(pgrp2>0 && tpgid2>0 && pgrp2==tpgid2 && status[0]!='?' && strchr(status,'+')==NULL) strcat(status,"+");
                }
            }
        }
        fclose(sf);
    }
    char exe[PATH_MAX]; get_exe_path(pid,exe);
    cout<<"Process Status -- {"<<status<<"}"<<endl;
    cout<<"memory -- "<<(strlen(memory)?memory:"0")<<endl;
    cout<<"Executable Path -- "<<exe<<endl;
    return 0;
}

int search_recursive(const char *dir,const char *target){
    DIR *dp=opendir(dir);
    if(dp==NULL) return 0;
    struct dirent *ent;
    while((ent=readdir(dp))!=NULL){
        if(strcmp(ent->d_name,".")==0 || strcmp(ent->d_name,"..")==0) continue;
        char full[PATH_MAX];
        snprintf(full,sizeof(full),"%s/%s",dir,ent->d_name);
        if(strcmp(ent->d_name,target)==0){ closedir(dp); return 1; }
        struct stat st;
        if(lstat(full,&st)==0 && S_ISDIR(st.st_mode)){
            if(search_recursive(full,target)){ closedir(dp); return 1; }
        }
    }
    closedir(dp);
    return 0;
}

int builtin_search(char *args[],int n){
    if(n!=2){ cout<<"Invalid arguments"<<endl; return 1; }
    cout<<(search_recursive(".",args[1])?"True":"False")<<endl;
    return 0;
}

int is_builtin(const char *s){
    return strcmp(s,"cd")==0 || strcmp(s,"echo")==0 || strcmp(s,"pwd")==0 || strcmp(s,"ls")==0 || strcmp(s,"pinfo")==0 || strcmp(s,"search")==0 || strcmp(s,"history")==0 || strcmp(s,"exit")==0;
}

void show_history(int n){
    int start=0;
    if(n>history_count) n=history_count;
    if(n<=0) return;
    start=history_count-n;
    for(int i=start;i<history_count;i++) cout<<history[i]<<endl;
}

int builtin_history(char *args[],int n){
    if(n>2){ cout<<"Invalid arguments"<<endl; return 1; }
    if(n==1) show_history(10);
    else{
        int x=atoi(args[1]);
        if(x<=0){ cout<<"Invalid arguments"<<endl; return 1; }
        show_history(x);
    }
    return 0;
}

int open_input(const char *file){
    int fd=open(file,O_RDONLY);
    if(fd==-1){ perror("Input file"); return -1; }
    if(dup2(fd,STDIN_FILENO)==-1){ perror("dup2"); close(fd); return -1; }
    close(fd);
    return 0;
}

int open_output(const char *file,int append){
    int fd=open(file,O_WRONLY|O_CREAT|(append?O_APPEND:O_TRUNC),0644);
    if(fd==-1){ perror("Output file"); return -1; }
    if(!append) fchmod(fd,0644);
    if(dup2(fd,STDOUT_FILENO)==-1){ perror("dup2"); close(fd); return -1; }
    close(fd);
    return 0;
}

int parse_redirection(char *s,int *infd,char *infile,int *outfd,char *outfile,int *append){
    *infd=0; *outfd=0; *append=0;
    infile[0]='\0'; outfile[0]='\0';
    char clean[MAX_LINE];
    int ci=0;
    int len=(int)strlen(s);
    for(int i=0;i<len;){
        if(s[i]=='<' || s[i]=='>'){
            char op=s[i++];
            int app=0;
            if(op=='>' && i<len && s[i]=='>'){ app=1; i++; }
            while(i<len && (s[i]==' ' || s[i]=='\t')) i++;
            if(i>=len || s[i]=='<' || s[i]=='>' || s[i]=='|'){
                cout<<"Invalid redirection"<<endl;
                return -1;
            }
            int start=i;
            while(i<len && s[i]!=' ' && s[i]!='\t' && s[i]!='<' && s[i]!='>' && s[i]!='|') i++;
            int flen=i-start;
            if(flen<=0){ cout<<"Invalid redirection"<<endl; return -1; }
            if(flen>=PATH_MAX) flen=PATH_MAX-1;
            if(op=='<'){
                strncpy(infile,s+start,flen); infile[flen]='\0'; *infd=1;
            }else{
                strncpy(outfile,s+start,flen); outfile[flen]='\0'; *outfd=1; *append=app;
            }
            if(ci>0 && clean[ci-1]!=' ' && clean[ci-1]!='\t') clean[ci++]=' ';
        }else{
            if(ci<MAX_LINE-1) clean[ci++]=s[i];
            i++;
        }
    }
    clean[ci]='\0';
    strcpy(s,clean);
    trim(s);
    return 0;
}

void strip_external_quotes(char *args[],int n){
    for(int i=0;i<n;i++){
        int len=(int)strlen(args[i]);
        if(len>=2 && ((args[i][0]=='\"' && args[i][len-1]=='\"') || (args[i][0]=='\'' && args[i][len-1]=='\''))){
            memmove(args[i],args[i]+1,len-2);
            args[i][len-2]='\0';
        }
    }
}

int execute_builtin(char *args[],int n){
    if(n==0) return 0;
    if(strcmp(args[0],"cd")==0) return builtin_cd(args,n);
    if(strcmp(args[0],"echo")==0) return builtin_echo(args,n);
    if(strcmp(args[0],"pwd")==0){ if(n!=1){cout<<"Invalid arguments"<<endl;return 1;} print_pwd(); return 0; }
    if(strcmp(args[0],"ls")==0) return builtin_ls(args,n);
    if(strcmp(args[0],"pinfo")==0) return builtin_pinfo(args,n);
    if(strcmp(args[0],"search")==0) return builtin_search(args,n);
    if(strcmp(args[0],"history")==0) return builtin_history(args,n);
    if(strcmp(args[0],"exit")==0) return 2;
    return 0;
}

int run_external(char *args[],int n,int background,const char *original){
    (void)n;
    block_sigchld();
    pid_t pid=fork();
    if(pid<0){ perror("fork"); unblock_sigchld(); return 1; }
    if(pid==0){
        unblock_sigchld();
        signal(SIGINT,SIG_DFL); signal(SIGTSTP,SIG_DFL); signal(SIGQUIT,SIG_DFL); signal(SIGTTIN,SIG_DFL); signal(SIGTTOU,SIG_DFL);
        setpgid(0,0);
        strip_external_quotes(args,n);
        execvp(args[0],args);
        perror("Command");
        _exit(127);
    }
    setpgid(pid,pid);
    if(background){
        cout<<pid<<endl;
        add_job(pid,original);
        unblock_sigchld();
        return 0;
    }
    foreground_pid=pid; foreground_pgid=pid; foreground_running=1;
    tcsetpgrp(STDIN_FILENO,pid);
    unblock_sigchld();
    int status;
    pid_t w=waitpid(pid,&status,WUNTRACED);
    tcsetpgrp(STDIN_FILENO,shell_pid);
    foreground_running=0;
    foreground_pid=-1; foreground_pgid=-1;
    if(w>0 && WIFSTOPPED(status)){
        cout<<"\n";
        add_job(pid,original);
    }else if(w>0 && WIFSIGNALED(status)) cout<<"\n";
    return 0;
}

int split_pipes(char *s,char *cmds[]){
    int n=0;
    int len=strlen(s);
    for(int i=0;i<len;i++){
        if(s[i]=='|' && (i==0 || i==len-1 || s[i+1]=='|')){
            cout<<"Invalid pipe"<<endl;
            return -1;
        }
    }
    char *p=strtok(s,"|");
    while(p!=NULL && n<MAX_CMDS){ trim(p); cmds[n++]=p; p=strtok(NULL,"|"); }
    return n;
}

int execute_single(char *s,int background){
    char input_file[PATH_MAX],output_file[PATH_MAX];
    int infd,outfd,append;
    if(parse_redirection(s,&infd,input_file,&outfd,output_file,&append)==-1) return 1;
    char *args[MAX_ARGS];
    int n=tokenize(s,args);
    if(n==0) return 0;
    if(is_builtin(args[0])){
        int savein=-1,saveout=-1;
        if(infd){ savein=dup(STDIN_FILENO); if(open_input(input_file)==-1){ if(savein!=-1)close(savein); return 1; } }
        if(outfd){ saveout=dup(STDOUT_FILENO); if(open_output(output_file,append)==-1){ if(savein!=-1){dup2(savein,STDIN_FILENO);close(savein);} return 1; } }
        int r=execute_builtin(args,n);
        if(savein!=-1){dup2(savein,STDIN_FILENO);close(savein);}
        if(saveout!=-1){dup2(saveout,STDOUT_FILENO);close(saveout);}
        return r;
    }
    if(infd || outfd){
        block_sigchld();
        pid_t pid=fork();
        if(pid<0){ perror("fork"); unblock_sigchld(); return 1; }
        if(pid==0){
            unblock_sigchld();
            signal(SIGINT,SIG_DFL); signal(SIGTSTP,SIG_DFL); setpgid(0,0);
            if(infd && open_input(input_file)==-1) _exit(1);
            if(outfd && open_output(output_file,append)==-1) _exit(1);
            strip_external_quotes(args,n);
            execvp(args[0],args); perror("Command"); _exit(127);
        }
        setpgid(pid,pid);
        if(background){
            cout<<pid<<endl;
            add_job(pid,s);
            unblock_sigchld();
        }else{
            foreground_pid=pid; foreground_pgid=pid; foreground_running=1;
            tcsetpgrp(STDIN_FILENO,pid);
            unblock_sigchld();
            int status; waitpid(pid,&status,WUNTRACED);
            tcsetpgrp(STDIN_FILENO,shell_pid);
            foreground_pid=-1; foreground_pgid=-1; foreground_running=0;
            if(WIFSTOPPED(status)){
                cout<<"\n";
                add_job(pid,s);
            }else if(WIFSIGNALED(status)) cout<<"\n";
        }
        return 0;
    }
    return run_external(args,n,background,s);
}

int execute_pipeline(char *s,int background){
    char *cmds[MAX_CMDS];
    int n=split_pipes(s,cmds);
    if(n<0) return 1;
    if(n<=1) return execute_single(s,background);
    int pipes[MAX_CMDS-1][2];
    for(int i=0;i<n-1;i++) if(pipe(pipes[i])==-1){ perror("pipe"); for(int j=0;j<i;j++){close(pipes[j][0]);close(pipes[j][1]);} return 1; }
    pid_t pids[MAX_CMDS];
    pid_t pgid=0;
    block_sigchld();
    for(int i=0;i<n;i++){
        char *args[MAX_ARGS];
        char input_file[PATH_MAX],output_file[PATH_MAX];
        int infd,outfd,append;
        if(parse_redirection(cmds[i],&infd,input_file,&outfd,output_file,&append)==-1){
            for(int j=0;j<n-1;j++){ close(pipes[j][0]); close(pipes[j][1]); }
            unblock_sigchld();
            return 1;
        }
        int argc=tokenize(cmds[i],args);
        if(argc==0){
            for(int j=0;j<n-1;j++){ close(pipes[j][0]); close(pipes[j][1]); }
            unblock_sigchld();
            return 1;
        }
        pids[i]=fork();
        if(pids[i]<0){
            perror("fork");
            for(int j=0;j<n-1;j++){ close(pipes[j][0]); close(pipes[j][1]); }
            unblock_sigchld();
            return 1;
        }
        if(pids[i]==0){
            if(pgid==0) setpgid(0,0); else setpgid(0,pgid);
            if(i>0) dup2(pipes[i-1][0],STDIN_FILENO);
            if(i<n-1) dup2(pipes[i][1],STDOUT_FILENO);
            if(infd && open_input(input_file)==-1) _exit(1);
            if(outfd && open_output(output_file,append)==-1) _exit(1);
            for(int j=0;j<n-1;j++){ close(pipes[j][0]); close(pipes[j][1]); }
            unblock_sigchld();
            signal(SIGINT,SIG_DFL); signal(SIGTSTP,SIG_DFL); signal(SIGQUIT,SIG_DFL);
            if(is_builtin(args[0])){
                int rr=execute_builtin(args,argc);
                cout.flush();
                fflush(stdout);
                _exit(rr);
            }
            strip_external_quotes(args,argc);
            execvp(args[0],args); perror("Command"); _exit(127);
        }
        if(pgid==0) pgid=pids[i];
        setpgid(pids[i],pgid);
    }
    for(int i=0;i<n-1;i++){ close(pipes[i][0]); close(pipes[i][1]); }
    if(background){
        cout<<pids[n-1]<<endl;
        add_job(pgid,s);
        unblock_sigchld();
        return 0;
    }
    foreground_pid=pids[n-1]; foreground_pgid=pgid; foreground_running=1;
    tcsetpgrp(STDIN_FILENO,pgid);
    unblock_sigchld();
    int status;
    int stopped=0,signaled=0;
    for(int i=0;i<n;i++){
        if(waitpid(pids[i],&status,WUNTRACED)>0){
            if(WIFSTOPPED(status)) stopped=1;
            if(WIFSIGNALED(status)) signaled=1;
        }
    }
    if(stopped || signaled) cout<<"\n";
    tcsetpgrp(STDIN_FILENO,shell_pid);
    foreground_pid=-1; foreground_pgid=-1; foreground_running=0;
    return 0;
}

int execute_command(char *s){
    trim(s);
    if(strlen(s)==0) return 0;
    int background=0;
    int len=(int)strlen(s);
    if(len>0 && s[len-1]=='&'){
        background=1; s[len-1]='\0'; trim(s);
    }
    return execute_pipeline(s,background);
}

int execute_command_with_background(char *s,int background){
    trim(s);
    if(strlen(s)==0) return 0;
    return execute_pipeline(s,background);
}

void process_input(char *line){
    char temp[MAX_LINE]; strcpy(temp,line);
    char *saveptr=NULL;
    char *p=strtok_r(temp,";",&saveptr);
    while(p!=NULL){
        trim(p);
        if(strlen(p)>0){
            char part[MAX_LINE];
            strncpy(part,p,MAX_LINE-1);
            part[MAX_LINE-1]='\0';

            char *q=part;
            while(1){
                char *amp=strchr(q,'&');
                if(amp==NULL){
                    trim(q);
                    if(strlen(q)>0){
                        int r=execute_command_with_background(q,0);
                        if(r==2) exit(0);
                    }
                    break;
                }

                *amp='\0';
                trim(q);
                if(strlen(q)>0){
                    int r=execute_command_with_background(q,1);
                    if(r==2) exit(0);
                }

                q=amp+1;
                trim(q);
                if(*q=='\0') break;
            }
        }
        p=strtok_r(NULL,";",&saveptr);
    }
}

int prefix_match(const char *s,const char *prefix){ return strncmp(s,prefix,strlen(prefix))==0; }

void add_match(char matches[][PATH_MAX],int *count,const char *s){
    if(*count>=MAX_MATCH) return;
    for(int i=0;i<*count;i++) if(strcmp(matches[i],s)==0) return;
    strncpy(matches[*count],s,PATH_MAX-1); matches[*count][PATH_MAX-1]='\0'; (*count)++;
}

void find_command_matches(const char *prefix,char matches[][PATH_MAX],int *count){
    const char *builtins[]={"cd","echo","pwd","ls","pinfo","search","history","exit"};
    for(int i=0;i<8;i++) if(prefix_match(builtins[i],prefix)) add_match(matches,count,builtins[i]);
    const char *path=getenv("PATH");
    if(path==NULL) return;
    char temp[PATH_MAX*4]; strncpy(temp,path,sizeof(temp)-1); temp[sizeof(temp)-1]='\0';
    char *p=strtok(temp,":");
    while(p!=NULL){
        DIR *dp=opendir(strlen(p)?p:".");
        if(dp!=NULL){
            struct dirent *e;
            while((e=readdir(dp))!=NULL){
                if(e->d_name[0]=='.' && prefix[0]!='.') continue;
                if(prefix_match(e->d_name,prefix)){
                    char full[PATH_MAX]; snprintf(full,sizeof(full),"%s/%s",strlen(p)?p:".",e->d_name);
                    struct stat st; if(stat(full,&st)==0 && st.st_mode&S_IXUSR) add_match(matches,count,e->d_name);
                }
            }
            closedir(dp);
        }
        p=strtok(NULL,":");
    }
}

void find_file_matches(const char *prefix,char matches[][PATH_MAX],int *count){
    char dir[PATH_MAX]; char base[PATH_MAX];
    const char *slash=strrchr(prefix,'/');
    if(slash!=NULL){
        int len=slash-prefix;
        if(len==0) strcpy(dir,"/"); else { strncpy(dir,prefix,len); dir[len]='\0'; }
        strcpy(base,slash+1);
    }else{ strcpy(dir,"."); strcpy(base,prefix); }
    DIR *dp=opendir(dir);
    if(dp==NULL) return;
    struct dirent *e;
    while((e=readdir(dp))!=NULL){
        if(prefix_match(e->d_name,base)){
            char out[PATH_MAX];
            if(slash!=NULL){
                if(strcmp(dir,"/")==0) snprintf(out,sizeof(out),"/%s",e->d_name);
                else{
                    strncpy(out,dir,sizeof(out)-1);
                    out[sizeof(out)-1]='\0';
                    strncat(out,"/",sizeof(out)-strlen(out)-1);
                    strncat(out,e->d_name,sizeof(out)-strlen(out)-1);
                }
            }else strcpy(out,e->d_name);
            add_match(matches,count,out);
        }
    }
    closedir(dp);
}

int common_prefix(char matches[][PATH_MAX],int count,char *out){
    if(count==0) return 0;
    strcpy(out,matches[0]);
    for(int i=1;i<count;i++){
        int j=0; while(out[j] && matches[i][j] && out[j]==matches[i][j]) j++;
        out[j]='\0';
    }
    return strlen(out)>0;
}

void redraw_input(const char *prompt,char *line,int len){
    cout<<"\r\033[2K"<<prompt<<line;
    cout.flush();
    cout<<"\r\033["<<strlen(prompt)+len+1<<"C";
    cout.flush();
}

int current_command_is(const char *line,int len,const char *name){
    int i=0;
    while(i<len && (line[i]==' ' || line[i]=='\t')) i++;
    int start=i;
    while(i<len && line[i]!=' ' && line[i]!='\t') i++;
    int n=i-start;
    return n==(int)strlen(name) && strncmp(line+start,name,n)==0;
}

void insert_tab_separator(char *line,int *len){
    if(*len<MAX_LINE-1){
        line[(*len)++]=' ';
        line[*len]='\0';
        cout<<' ';
        cout.flush();
    }
}

void autocomplete(char *line,int *len,const char *prompt){
    // TAB on empty/whitespace-only input is a no-op.
    // For command arguments that are normally space-delimited (notably echo),
    // and for completed ls options, TAB acts as a separator so pasted/typed
    // TAB-delimited commands parse exactly like space-delimited commands.
    if(*len==0 || line[*len-1]==' ' || line[*len-1]=='\t') return;
    int start=*len;
    while(start>0 && line[start-1]!=' ' && line[start-1]!='\t') start--;
    char current[PATH_MAX];
    int clen=*len-start; if(clen>=PATH_MAX) clen=PATH_MAX-1;
    strncpy(current,line+start,clen); current[clen]='\0';
    if(current_command_is(line,*len,"echo") || current_command_is(line,*len,"pwd") ||
       current_command_is(line,*len,"history") || current_command_is(line,*len,"pinfo") ||
       current_command_is(line,*len,"search") ||
       (current_command_is(line,*len,"cd") && strcmp(current,"cd")==0)){
        insert_tab_separator(line,len);
        return;
    }
    if(current_command_is(line,*len,"ls") && (current[0]=='-' || strcmp(current,"ls")==0)){
        insert_tab_separator(line,len);
        return;
    }
    // If the first token is already a complete command name, TAB is a
    // delimiter rather than another completion request. This makes real
    // TAB-delimited input behave exactly like space-delimited input.
    if(start==0){
        char cmatches[MAX_MATCH][PATH_MAX]; int ccount=0;
        find_command_matches(current,cmatches,&ccount);
        if(ccount==1 && strcmp(cmatches[0],current)==0){
            insert_tab_separator(line,len);
            return;
        }
    }
    char prefix[PATH_MAX];
    int plen=*len-start; if(plen>=PATH_MAX) plen=PATH_MAX-1;
    strncpy(prefix,line+start,plen); prefix[plen]='\0';
    char matches[MAX_MATCH][PATH_MAX]; int count=0;
    if(start==0) find_command_matches(prefix,matches,&count);
    else find_file_matches(prefix,matches,&count);
    if(count==0) return;
    char common[PATH_MAX]; common_prefix(matches,count,common);
    if(count==1){
        strcpy(line+start,matches[0]); *len=start+strlen(matches[0]); line[*len]='\0'; redraw_input(prompt,line,*len); return;
    }
    if(strlen(common)>strlen(prefix)){
        strcpy(line+start,common); *len=start+strlen(common); line[*len]='\0'; redraw_input(prompt,line,*len); return;
    }
    cout<<"\n";
    for(int i=0;i<count;i++){ cout<<matches[i]; if(i+1<count) cout<<" "; }
    cout<<"\n";
    print_prompt(); cout<<line; cout.flush();
}

int read_line_interactive(char *line,const char *prompt){
    struct termios oldt,newt;
    if(tcgetattr(STDIN_FILENO,&oldt)==-1) return -1;
    newt=oldt;
    newt.c_lflag &= ~(ICANON|ECHO);
    newt.c_cc[VMIN]=1; newt.c_cc[VTIME]=0;
    if(tcsetattr(STDIN_FILENO,TCSANOW,&newt)==-1) return -1;
    int len=0; line[0]='\0'; history_pos=history_count;
    cout<<prompt; cout.flush();
    while(1){
        char c;
        ssize_t r=read(STDIN_FILENO,&c,1);
        if(r<0 && errno==EINTR){
            if(sigint_no_foreground || sigtstp_no_foreground){
                sigint_no_foreground=0;
                sigtstp_no_foreground=0;
                cout<<"\n";
                print_prompt();
                cout<<line;
                cout.flush();
            }
            continue;
        }
        if(r<=0){ tcsetattr(STDIN_FILENO,TCSANOW,&oldt); return -1; }
        if(c=='\n' || c=='\r'){
            cout<<"\n"; break;
        }
        if(c==4){
            if(len==0){
                cout<<"^D\n";
                tcsetattr(STDIN_FILENO,TCSANOW,&oldt);
                return 2;
            }
            continue;
        }
        if(c==9){ autocomplete(line,&len,prompt); continue; }
        if(c==127 || c==8){
            if(len>0){ len--; line[len]='\0'; cout<<"\b \b"; cout.flush(); }
            continue;
        }
        if(c==27){
            char a,b;
            if(read(STDIN_FILENO,&a,1)<=0) continue;
            if(a!='[') continue;
            if(read(STDIN_FILENO,&b,1)<=0) continue;
            if(b=='A'){
                if(history_count>0 && history_pos>0){ history_pos--; strcpy(line,history[history_pos]); len=strlen(line); redraw_input(prompt,line,len); }
            }else if(b=='B'){
                if(history_pos<history_count-1){ history_pos++; strcpy(line,history[history_pos]); len=strlen(line); redraw_input(prompt,line,len); }
                else if(history_pos==history_count-1){ history_pos=history_count; len=0; line[0]='\0'; redraw_input(prompt,line,len); }
            }
            continue;
        }
        if(isprint((unsigned char)c)){
            if(len<MAX_LINE-1){ line[len++]=c; line[len]='\0'; cout<<c; cout.flush(); }
        }
    }
    tcsetattr(STDIN_FILENO,TCSANOW,&oldt);
    return 0;
}

int main(){
    shell_pid=getpid();
    if(getcwd(shell_home,sizeof(shell_home))==NULL){ perror("getcwd"); return 1; }
    strncpy(history_file,shell_home,sizeof(history_file)-1);
    history_file[sizeof(history_file)-1]='\0';
    strncat(history_file,"/",sizeof(history_file)-strlen(history_file)-1);
    strncat(history_file,HISTORY_FILE,sizeof(history_file)-strlen(history_file)-1);
    strcpy(previous_dir,shell_home);
    load_history();
    memset(jobs,0,sizeof(jobs));
    install_signals();
    setpgid(shell_pid,shell_pid);
    tcsetpgrp(STDIN_FILENO,shell_pid);

    while(1){
        reap_background();
        char prompt[MAX_LINE]; get_prompt(prompt);
        char line[MAX_LINE];
        int r=read_line_interactive(line,prompt);
        if(r==-1) break;
        if(r==2) break;
        if(strlen(line)==0) continue;
        add_history(line);
        process_input(line);
    }
    cout<<endl;
    return 0;
}
