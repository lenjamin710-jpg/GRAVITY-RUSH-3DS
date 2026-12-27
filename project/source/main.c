#include <3ds.h>
#include <citro3d.h>
#include <citro2d.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

#define W 400
#define H 240
#define PI 3.14159265f
static float stereo_eye=0.0f;
static float yaw_sin=0.0f, yaw_cos=1.0f;
typedef struct { float x,y,z; } V3;
typedef struct { uint8_t r,g,b; } Color;
typedef struct { V3 p; Color c; } Vertex;
static float depthbuf[W*H];
static float px, pz, player_y, vy, vx=0.0f, vz=0.0f, yaw=0.0f;
static float gravity_dir_yaw=0.0f, gravity_dir_pitch=1.5707963f;
static bool gravity=false, dialogue=false;
static bool cinematic=true;
static int cinematic_frame=0;
static int dialogue_ticks=0;
static int opening_stage=0; /* 0: manzana, 1: despertar con Dusty, 2: juego */
static float apple_y=5.8f;
static float camera_y=2.4f;
static float camera_pitch=0.28f;
static float cinematic_focal=190.0f;
static int line=0, mission=0;
static int chapter_stage=0, dialogue_end=5, dialogue_after_stage=-1, navi_hp=3;
static bool dumpster_exit=false;
static float attack_flash=0.0f;
static float child_x=5.6f, child_z=-7.4f;
static float nevi_x=5.0f, nevi_z=-6.2f;
static float dusty_x=1.15f, dusty_z=0.55f;
static int touch_aim_x=160, touch_aim_y=120;
static bool touch_aim_active=false;
static float landing_flash=0.0f, gravity_flash=0.0f;
static float gravity_energy=100.0f;
static float dodge_cooldown=0.0f;
static float gravity_kick_cooldown=0.0f;
static float nevi_hit_flash=0.0f;
static float nevi_ai_phase=0.0f;
static bool nevi_locked=false;
static float anim_time=0.0f;
static float flight_pose_blend=0.0f;
static float gait_phase=0.0f;
static float night_amount(void){
    /* Ciclo visual lento: amanecer, dia, atardecer y noche. */
    float phase=anim_time*0.0008f;
    return 0.5f-0.5f*cosf(phase);
}
static float house_fall_progress=0.0f;
static float house_resist=0.0f;
static float move_amount=0.0f;
static float walk_vx=0.0f, walk_vz=0.0f;
static bool crystals[3]={false,false,false};
static int crystal_count=0;
/* Destello breve al absorber un cristal: posicion y tiempo del ultimo pickup. */
static float crystal_pickup_flash=0.0f;
static float crystal_pickup_x=0.0f, crystal_pickup_z=0.0f;
static const char *talk[]={
 "KAT: Donde estoy...? Que lugar tan extrano.",
 "DUSTY: Miau.",
 "KAT: Estoy bien...? No recuerdo como llegue aqui.",
 "KAT: No recuerdo nada. Primero debo orientarme.",
 "KAT: Necesito encontrar una salida de este lugar.",
 "KAT: Ese gato... me esta siguiendo. Tu hiciste esto?",
 "AUJEAN: Tu! Necesito ayuda. Mi hijo, Eugie, sigue ahi abajo.",
 "KAT: Tranquilo. Lo encontrare y lo traere de vuelta.",
 "AUJEAN: Algo horrible aparecio entre las casas. Por favor, date prisa.",
 "TUTORIAL: MUEVETE CON EL CIRCLE PAD O LA CRUCETA.",
 "TUTORIAL: PULSA B PARA SALTAR.",
 "DUSTY: Miau... Una luz envuelve a Kat. Su poder despierta.",
 "KAT: Esa criatura debe ser un Nevi. Voy a apartarlo del camino.",
 "TUTORIAL: ACERCATE Y PULSA A PARA ATACAR.",
 "KAT: Ya esta a salvo. Tengo que encontrar al hijo del anciano.",
 "NEVI: La criatura retrocede entre la tormenta.",
 "EUGIE: Me encontraste! Pense que no podria salir de aqui.",
 "EUGIE: Espera... esa es nuestra casa! Se esta moviendo!",
 "KAT: No te alejes! Voy a intentar detenerla!",
 "EUGIE: No... nuestro hogar... Ya no esta.",
 "AUJEAN: Mi casa... Todo lo que teniamos... Que has hecho?",
 "KAT: Yo solo queria ayudar... No se como detenerlo.",
 "KAT: Una puerta...? No estaba ahi antes. Que habra detras?",
 "KAT: No puedo quedarme. Tengo que escapar de aqui.",
 "DUSTY: Miau...",
 "CAPITULO 1: La puerta misteriosa.",
 "KAT: Dusty... creo que quieres que te siga. Vamos, ensename el camino.",
 "DUSTY: Miau! (Dusty corre hacia unas escaleras entre los escombros.)",
 "KAT: Es la unica salida. Subire por aqui hasta llegar a la ciudad."
};
static const char *objectives[]={
 "OBJETIVO: Explora la plaza.",
 "OBJETIVO: Prueba el salto y la gravedad.",
 "OBJETIVO: Llega hasta la torre.",
 "CAPITULO 1: Primer contacto - prueba completada."
};

static V3 v3(float x,float y,float z){ V3 v={x,y,z}; return v; }
static Color rgb(int r,int g,int b){ Color c={(uint8_t)r,(uint8_t)g,(uint8_t)b}; return c; }
static Color lit(Color c,float light){
    /* Ambiente tenue con matiz frio; conserva contraste y legibilidad. */
    float night=night_amount();
    float ambient=0.84f-0.10f*night;
    float r=(float)c.r*light*ambient*1.025f;
    float g=(float)c.g*light*ambient*1.015f;
    float b=(float)c.b*light*(ambient+0.035f)*1.045f;
    Color out={(uint8_t)fminf(255.0f,r),(uint8_t)fminf(255.0f,g),(uint8_t)fminf(255.0f,b)};
    return out;
}
static Color toon_band(Color c,int band){
    static const float levels[6]={0.60f,0.82f,0.94f,0.70f,1.08f,0.52f};
    return lit(c,levels[band%6]);
}

static V3 sub(V3 a,V3 b){ return v3(a.x-b.x,a.y-b.y,a.z-b.z); }
static V3 cross(V3 a,V3 b){ return v3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x); }
static float dot(V3 a,V3 b){ return a.x*b.x+a.y*b.y+a.z*b.z; }

static bool project(V3 p,float eye,float *x,float *y,float *z){
    float sn=yaw_sin, cs=yaw_cos;
    float dx=p.x-px, dz=p.z-pz;
    /* Camara tercera persona: fija detras de Kat (+Z), mirando hacia delante (-Z).
       El objetivo queda centrado en Kat; la inclinacion no introduce un gran
       desplazamiento vertical artificial al inicio. */
    float rx=dx*cs-dz*sn;
    float rz=dx*sn+dz*cs;
    float camz=8.0f-rz;
    float camy=(p.y-camera_y)*0.94f-rz*camera_pitch;
    float depth=camz-0.18f*camy;
    if(depth<0.25f) return false;
    const float focal=cinematic_focal;
    *x=W*0.5f+(rx-stereo_eye)*focal/depth;
    *y=H*0.53f-camy*focal/depth;
    *z=depth;
    return true;
}
static void put(uint8_t *fb,int x,int y,Color c){
    if(x<0||x>=W||y<0||y>=H)return;
    int i=(x*H+(H-1-y))*3;
    fb[i]=c.b; fb[i+1]=c.g; fb[i+2]=c.r;
}
static float edge(float ax,float ay,float bx,float by,float x,float y){
    return (x-ax)*(by-ay)-(y-ay)*(bx-ax);
}
static void tri(uint8_t *fb,Vertex a,Vertex b,Vertex c,float eye){
    float ax,ay,az,bx,by,bz,cx,cy,cz;
    if(!project(a.p,eye,&ax,&ay,&az)||!project(b.p,eye,&bx,&by,&bz)||!project(c.p,eye,&cx,&cy,&cz))return;
    float area=edge(ax,ay,bx,by,cx,cy);
    if(fabsf(area)<0.001f)return;
    int minx=(int)fmaxf(0.0f,floorf(fminf(ax,fminf(bx,cx))));
    int maxx=(int)fminf((float)(W-1),ceilf(fmaxf(ax,fmaxf(bx,cx))));
    int miny=(int)fmaxf(0.0f,floorf(fminf(ay,fminf(by,cy))));
    int maxy=(int)fminf((float)(H-1),ceilf(fmaxf(ay,fmaxf(by,cy))));
    if(minx>maxx||miny>maxy)return;
    const float inv_area=1.0f/area;
    const float e0_dx=cy-by, e0_dy=bx-cx;
    const float e1_dx=ay-cy, e1_dy=cx-ax;
    const float e2_dx=by-ay, e2_dy=ax-bx;
    float row0=edge(bx,by,cx,cy,(float)minx+0.5f,(float)miny+0.5f);
    float row1=edge(cx,cy,ax,ay,(float)minx+0.5f,(float)miny+0.5f);
    float row2=edge(ax,ay,bx,by,(float)minx+0.5f,(float)miny+0.5f);
    for(int y=miny;y<=maxy;y++){
        float e0=row0,e1=row1,e2=row2;
        for(int x=minx;x<=maxx;x++){
            if((area>0.0f && e0>=0.0f && e1>=0.0f && e2>=0.0f) ||
               (area<0.0f && e0<=0.0f && e1<=0.0f && e2<=0.0f)){
                float w0=e0*inv_area,w1=e1*inv_area,w2=e2*inv_area;
                float z=w0*az+w1*bz+w2*cz;
                int k=x+y*W;
                if(z<depthbuf[k]){
                    depthbuf[k]=z;
                    Color col=rgb((int)(w0*a.c.r+w1*b.c.r+w2*c.c.r),
                                  (int)(w0*a.c.g+w1*b.c.g+w2*c.c.g),
                                  (int)(w0*a.c.b+w1*b.c.b+w2*c.c.b));
                    put(fb,x,y,col);
                }
            }
            e0+=e0_dx;e1+=e1_dx;e2+=e2_dx;
        }
        row0+=e0_dy;row1+=e1_dy;row2+=e2_dy;
    }
}
static void quad(uint8_t *fb,V3 a,V3 b,V3 c,V3 d,Color col){
    Vertex A={a,col},B={b,col},C={c,col},D={d,col};
    tri(fb,A,B,C,0); tri(fb,A,C,D,0);
}
static void box(uint8_t *fb,float x,float y,float z,float sx,float sy,float sz,Color c){
    V3 p[8]={
      {x-sx/2,y,z-sz/2},{x+sx/2,y,z-sz/2},{x+sx/2,y+sy,z-sz/2},{x-sx/2,y+sy,z-sz/2},
      {x-sx/2,y,z+sz/2},{x+sx/2,y,z+sz/2},{x+sx/2,y+sy,z+sz/2},{x-sx/2,y+sy,z+sz/2}};
    int faces[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
    for(int i=0;i<6;i++){
        Color fc=toon_band(c,i);
        Vertex a={p[faces[i][0]],fc},b={p[faces[i][1]],fc},d={p[faces[i][2]],fc},e={p[faces[i][3]],fc};
        tri(fb,a,b,d,0);tri(fb,a,d,e,0);
    }
}

static void box_lean(uint8_t *fb,float x,float y,float z,float sx,float sy,float sz,float angle,Color c){
    V3 p[8]={
      {x-sx/2,y,z-sz/2},{x+sx/2,y,z-sz/2},{x+sx/2,y+sy,z-sz/2},{x-sx/2,y+sy,z-sz/2},
      {x-sx/2,y,z+sz/2},{x+sx/2,y,z+sz/2},{x+sx/2,y+sy,z+sz/2},{x-sx/2,y+sy,z+sz/2}};
    float cy=y+sy*0.5f, cs=cosf(angle), sn=sinf(angle);
    for(int i=0;i<8;i++){float dx=p[i].x-x,dy=p[i].y-cy;p[i].x=x+dx*cs-dy*sn;p[i].y=cy+dx*sn+dy*cs;}
    int faces[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
    for(int i=0;i<6;i++){
        Color fc=toon_band(c,i);
        Vertex a={p[faces[i][0]],fc},b={p[faces[i][1]],fc},d={p[faces[i][2]],fc},e={p[faces[i][3]],fc};
        tri(fb,a,b,d,0);tri(fb,a,d,e,0);
    }
}
static void ellipsoid(uint8_t *fb,float cx,float cy,float cz,float rx,float ry,float rz,Color col){
    /* Malla low-poly optimizada para el rasterizador por software de 3DS. */
    const int rings=2, sides=6;
    for(int j=0;j<rings;j++){
        float a0=-1.5707963f+PI*(float)j/(float)rings;
        float a1=-1.5707963f+PI*(float)(j+1)/(float)rings;
        for(int i=0;i<sides;i++){
            float b0=2.0f*PI*(float)i/(float)sides;
            float b1=2.0f*PI*(float)(i+1)/(float)sides;
            V3 p0=v3(cx+rx*cosf(a0)*cosf(b0),cy+ry*sinf(a0),cz+rz*cosf(a0)*sinf(b0));
            V3 p1=v3(cx+rx*cosf(a0)*cosf(b1),cy+ry*sinf(a0),cz+rz*cosf(a0)*sinf(b1));
            V3 p2=v3(cx+rx*cosf(a1)*cosf(b1),cy+ry*sinf(a1),cz+rz*cosf(a1)*sinf(b1));
            V3 p3=v3(cx+rx*cosf(a1)*cosf(b0),cy+ry*sinf(a1),cz+rz*cosf(a1)*sinf(b0));
            Color band=toon_band(col,j<2?0:(j<4?2:4));
            Vertex A={p0,band},B={p1,band},C={p2,band},D={p3,band};
            tri(fb,A,B,C,0); tri(fb,A,C,D,0);
        }
    }
}


/* Manzana de la cinematica: malla propia de alta resolucion, con cintura,
   hombros anchos y una pequena hendidura en la parte superior. */
static void draw_opening_apple(uint8_t *fb,float cy,int frame){
    const int rings=14, sides=20;
    const float spin=(float)frame*0.018f;
    const float cs=cosf(spin), sn=sinf(spin);
    for(int j=0;j<rings;j++){
        float t0=-1.5707963f+PI*(float)j/(float)rings;
        float t1=-1.5707963f+PI*(float)(j+1)/(float)rings;
        for(int i=0;i<sides;i++){
            float a0=2.0f*PI*(float)i/(float)sides;
            float a1=2.0f*PI*(float)(i+1)/(float)sides;
            float ts[2]={t0,t1}, as[2]={a0,a1};
            V3 p[4];
            int k=0;
            for(int q=0;q<2;q++)for(int w=0;w<2;w++){
                float t=ts[q], a=as[w];
                float st=sinf(t), ct=cosf(t);
                float shoulder=1.0f+0.16f*ct-0.08f*st;
                float radius=0.53f*ct*shoulder;
                float yy=cy+0.61f*st;
                /* Hundimiento central en la corona superior e inferior. */
                if(st>0.82f) yy-=0.075f*((st-0.82f)/0.18f)*(1.0f-0.25f*cosf(5.0f*a));
                if(st< -0.88f) yy+=0.035f*((-st-0.88f)/0.12f);
                float x=radius*cosf(a), z=radius*sinf(a);
                p[k++]=v3(-0.25f+x*cs-z*sn,yy,1.2f+x*sn+z*cs);
            }
            Color shade=toon_band(rgb(238,18,32),j<3?0:(j>10?3:1));
            Vertex A={p[0],shade},B={p[1],shade},C={p[3],shade},D={p[2],shade};
            tri(fb,A,B,C,0); tri(fb,A,C,D,0);
        }
    }
    /* Tallo y hoja giran junto con el fruto para que no parezcan separados. */
    float hx=-0.25f, hz=1.2f;
    float sx=hx+0.04f*cs, sz=hz+0.04f*sn;
    ellipsoid(fb,sx,cy+0.585f,sz,0.045f,0.13f,0.045f,rgb(104,65,35));
    ellipsoid(fb,sx+0.13f*cs,cy+0.64f,sz+0.13f*sn,0.19f,0.035f,0.085f,rgb(67,145,65));
    ellipsoid(fb,sx+0.13f*cs,cy+0.65f,sz+0.13f*sn,0.12f,0.012f,0.045f,rgb(123,184,83));
}


/* Transformacion de coordenadas locales de Kat para que mire hacia
   delante respecto a la camara, como en una camara de seguimiento. */
static void kat_point(float x,float z,float *wx,float *wz){
    float dx=x-px, dz=z-pz;
    float cs=yaw_cos, sn=yaw_sin;
    *wx=px+dx*cs+dz*sn;
    *wz=pz-dx*sn+dz*cs;
}
static void kat_ellipsoid(uint8_t *fb,float x,float y,float z,float rx,float ry,float rz,Color c){
    float wx,wz; kat_point(x,z,&wx,&wz);
    ellipsoid(fb,wx,y,wz,rx,ry,rz,c);
}
static void kat_box(uint8_t *fb,float x,float y,float z,float sx,float sy,float sz,Color c){
    float wx,wz; kat_point(x,z,&wx,&wz);
    box(fb,wx,y,wz,sx,sy,sz,c);
}

static void bench(uint8_t *fb,float x,float z){
    Color wood=rgb(105,61,48), iron=rgb(54,48,49);
    box(fb,x,0.48f,z,1.35f,0.12f,0.42f,wood);
    box(fb,x,0.88f,z-0.17f,1.35f,0.48f,0.12f,wood);
    box(fb,x-0.52f,0.05f,z,0.10f,0.48f,0.10f,iron);
    box(fb,x+0.52f,0.05f,z,0.10f,0.48f,0.10f,iron);
}
static void lamp(uint8_t *fb,float x,float z){
    /* Pequeno charco de luz calida en el suelo y farol visible a distancia. */
    box(fb,x,0.012f,z,1.05f,0.018f,1.05f,rgb(91,75,59));
    box(fb,x,0.0f,z,0.12f,2.5f,0.12f,rgb(61,52,48));
    box(fb,x,2.45f,z,0.42f,0.22f,0.42f,rgb(83,65,53));
    ellipsoid(fb,x,2.78f,z,0.30f,0.36f,0.30f,rgb(118,91,61));
    ellipsoid(fb,x,2.78f,z,0.19f,0.24f,0.19f,rgb(255,211,143));
}
static void market_stall(uint8_t *fb,float x,float z,Color roof){
    box(fb,x,0.0f,z,2.45f,0.95f,1.25f,rgb(105,66,48));
    box(fb,x,0.95f,z,2.55f,0.10f,1.35f,rgb(177,126,83));
    box(fb,x,1.72f,z,2.85f,0.16f,1.65f,roof);
    box(fb,x-1.05f,1.0f,z,0.10f,0.85f,0.10f,rgb(74,55,48));
    box(fb,x+1.05f,1.0f,z,0.10f,0.85f,0.10f,rgb(74,55,48));
    box(fb,x,1.22f,z-0.70f,2.35f,0.34f,0.06f,rgb(218,184,132));
}
static void draw_npc(uint8_t *fb,float x,float z,float phase,Color coat,Color hair){
    /* Habitante low-poly: cabeza, cabello, torso, brazos y piernas animadas. */
    float walk=sinf(anim_time*3.2f+phase)*0.13f;
    float lift=fmaxf(0.0f,cosf(anim_time*3.2f+phase))*0.055f;
    Color skin=rgb(218,169,139), shadow=rgb(54,46,57);
    ellipsoid(fb,x-0.075f,0.30f+lift,z+walk,0.075f,0.25f,0.085f,shadow);
    ellipsoid(fb,x+0.075f,0.30f-lift,z-walk,0.075f,0.25f,0.085f,shadow);
    float react_dx=x-px, react_dz=z-pz;
    float react=(react_dx*react_dx+react_dz*react_dz<5.0f && move_amount>0.35f) ? 0.045f*sinf(anim_time*5.0f) : 0.0f;
    ellipsoid(fb,x,0.70f+react,z,0.205f,0.25f,0.16f,coat);
    ellipsoid(fb,x,0.77f,z-0.015f,0.15f,0.17f,0.145f,coat);
    ellipsoid(fb,x-0.205f,0.68f,z+walk*0.5f,0.075f,0.19f,0.08f,skin);
    ellipsoid(fb,x+0.205f,0.68f,z-walk*0.5f,0.075f,0.19f,0.08f,skin);
    ellipsoid(fb,x,1.08f,z-0.01f,0.155f,0.18f,0.14f,skin);
    ellipsoid(fb,x,1.205f,z+0.025f,0.17f,0.105f,0.15f,hair);
    ellipsoid(fb,x-0.14f,1.09f,z+0.015f,0.055f,0.19f,0.075f,hair);
    ellipsoid(fb,x+0.14f,1.09f,z+0.015f,0.055f,0.19f,0.075f,hair);
    /* ojos oscuros pequeños, integrados en la cara */
    ellipsoid(fb,x-0.052f,1.095f,z-0.139f,0.022f,0.031f,0.012f,rgb(54,42,43));
    ellipsoid(fb,x+0.052f,1.095f,z-0.139f,0.022f,0.031f,0.012f,rgb(54,42,43));
}
static void draw_old_man(uint8_t *fb){
    float x=2.7f,z=-1.8f;
    float breathe=0.025f*sinf(anim_time*1.7f);
    float gesture=fmaxf(0.0f,sinf(anim_time*1.25f+0.8f))*0.20f;
    ellipsoid(fb,x-0.07f,0.31f,z,0.075f,0.29f,0.08f,rgb(75,62,57));
    ellipsoid(fb,x+0.07f,0.31f,z,0.075f,0.29f,0.08f,rgb(75,62,57));
    ellipsoid(fb,x,0.76f+breathe,z,0.24f,0.34f,0.17f,rgb(105,112,124));
    ellipsoid(fb,x-0.25f,0.67f+breathe,z+0.025f,0.07f,0.25f,0.08f,rgb(188,151,126));
    ellipsoid(fb,x+0.25f,0.67f+gesture,z-0.08f,0.07f,0.25f,0.08f,rgb(188,151,126));
    ellipsoid(fb,x,1.23f+breathe,z,0.17f,0.19f,0.15f,rgb(207,168,143));
    ellipsoid(fb,x,1.34f+breathe,z+0.025f,0.18f,0.10f,0.16f,rgb(221,218,203));
    ellipsoid(fb,x-0.12f,1.19f+breathe,z+0.02f,0.07f,0.13f,0.08f,rgb(221,218,203));
    ellipsoid(fb,x+0.12f,1.19f+breathe,z+0.02f,0.07f,0.13f,0.08f,rgb(221,218,203));
    box(fb,x+0.36f,0.0f,z-0.02f,0.045f,0.94f,0.045f,rgb(91,62,45));
    ellipsoid(fb,x+0.36f,0.96f,z-0.02f,0.07f,0.07f,0.07f,rgb(178,143,95));
}
static void draw_child(uint8_t *fb){
    float x=child_x,z=child_z;
    float walk=chapter_stage>=13? sinf(anim_time*8.0f)*0.13f*move_amount:0.025f*sinf(anim_time*1.4f);
    float lift=chapter_stage>=13? fmaxf(0.0f,cosf(anim_time*8.0f))*0.075f*move_amount:0.0f;
    float bob=0.025f*sinf(anim_time*2.2f);
    ellipsoid(fb,x-0.06f,0.22f+lift,z+walk,0.06f,0.20f,0.06f,rgb(52,49,64));
    ellipsoid(fb,x+0.06f,0.22f+fmaxf(0.0f,-cosf(anim_time*8.0f))*0.075f*move_amount,z-walk,0.06f,0.20f,0.06f,rgb(52,49,64));
    ellipsoid(fb,x,0.57f+bob,z,0.17f,0.22f,0.13f,rgb(83,133,154));
    ellipsoid(fb,x-0.20f,0.57f+bob+walk*0.45f,z,0.045f,0.16f,0.05f,rgb(225,185,157));
    ellipsoid(fb,x+0.20f,0.57f+bob-walk*0.45f,z,0.045f,0.16f,0.05f,rgb(225,185,157));
    ellipsoid(fb,x,0.91f+bob,z,0.13f,0.15f,0.12f,rgb(225,185,157));
    ellipsoid(fb,x,1.02f+bob,z+0.015f,0.14f,0.08f,0.13f,rgb(111,77,56));
}
static void draw_family_home(uint8_t *fb){
    if(chapter_stage<10 || house_fall_progress>=1.0f)return;
    float p=house_fall_progress;
    float slide=p*p*(3.0f-2.0f*p);
    float x=4.15f+slide*2.1f+house_resist*0.025f*sinf(anim_time*18.0f), z=-2.72f+slide*0.9f;
    float y=0.15f-slide*2.2f;
    float tilt=slide*0.52f;
    /* La casa se inclina de verdad mientras resbala hacia el vacio. */
    float sx=1.0f-0.20f*slide;
    box_lean(fb,x,y,z,2.35f*sx,1.75f*sx,1.45f*sx,tilt,rgb(151,112,88));
    box_lean(fb,x,y+1.75f*sx,z,2.55f*sx,0.22f*sx,1.65f*sx,tilt,rgb(91,64,75));
    box_lean(fb,x-0.72f*sx,y+0.55f*sx,z-0.74f*sx,0.42f*sx,0.75f*sx,0.08f*sx,tilt,rgb(75,105,116));
    box_lean(fb,x+0.55f*sx,y+0.55f*sx,z-0.74f*sx,0.42f*sx,0.75f*sx,0.08f*sx,tilt,rgb(75,105,116));
    box_lean(fb,x,y+0.18f,z+0.80f,2.1f*sx,0.12f,0.12f,tilt,rgb(109,79,67));
}
static void draw_fallen_home(uint8_t *fb){
    if(house_fall_progress<1.0f)return;
    box(fb,5.75f,-1.72f,-1.82f,0.82f,0.28f,0.14f,rgb(105,91,83));
    box(fb,6.28f,-1.94f,-1.42f,0.48f,0.20f,0.12f,rgb(126,105,91));
    box(fb,5.35f,-2.05f,-1.25f,0.36f,0.14f,0.16f,rgb(91,82,79));
}
static void draw_giant_hand(uint8_t *fb){
    if(chapter_stage<10 || chapter_stage>=12)return;
    /* La mano oscila y se cierra lentamente mientras la tormenta arrecia. */
    float sway=0.19f*sinf(anim_time*1.8f);
    float reach=0.10f*sinf(anim_time*2.7f);
    float grip=0.5f+0.5f*sinf(anim_time*1.35f);
    float officer_swing=0.13f*sinf(anim_time*2.2f+0.7f);
    float ox=6.2f+sway+officer_swing;
    ellipsoid(fb,6.3f+sway*0.45f,3.8f+reach,-7.2f,0.58f,1.55f,0.58f,rgb(35,29,53));
    ellipsoid(fb,6.15f+sway,2.65f+reach,-7.0f,0.82f,0.62f,0.52f,rgb(43,34,66));
    for(int i=0;i<5;i++){
        float fx=5.55f+(float)i*0.30f;
        float curl=grip*(0.10f+(float)(i%2)*0.035f);
        float fy=2.05f+reach-curl;
        ellipsoid(fb,fx+sway+officer_swing*0.18f,fy,-7.0f,
                  0.16f,0.62f-curl*0.45f,0.17f,rgb(48,37,72));
    }
    /* El agente atrapado se balancea bajo la mano; movimiento suave, sin detalles graficos. */
    ellipsoid(fb,ox,1.10f+reach*0.35f,-6.95f,0.20f,0.28f,0.15f,rgb(63,93,133));
    ellipsoid(fb,ox+0.035f,1.48f+reach*0.35f,-6.95f,0.13f,0.14f,0.12f,rgb(218,177,148));
    ellipsoid(fb,ox-0.025f,0.78f+reach*0.35f,-6.95f,0.13f,0.22f,0.13f,rgb(39,39,51));
}
static void draw_mystery_door(uint8_t *fb){
    if(chapter_stage<16)return;
    float glow=0.05f+0.04f*sinf(anim_time*3.0f);
    box(fb,7.2f,0.0f,-8.8f,1.65f,2.8f,0.22f,rgb(70,54,75));
    box(fb,7.2f,0.12f,-8.64f,1.22f,2.48f,0.08f,rgb(32,29,48));
    box(fb,7.2f,0.18f,-8.57f,0.88f,2.18f,0.035f,rgb(91,66,113));
    ellipsoid(fb,7.68f,1.25f+glow,-8.48f,0.07f,0.07f,0.05f,rgb(238,198,117));
}
static void draw_navi(uint8_t *fb){
    if(chapter_stage<10 || chapter_stage>=11)return;
    float lunge=fmaxf(0.0f,sinf(anim_time*2.1f))*0.42f;
    float x=nevi_x,z=nevi_z,bob=0.16f*sinf(anim_time*2.8f);
    float pulse=1.0f+0.07f*sinf(anim_time*5.0f);
    Color core=attack_flash>0.0f?rgb(232,118,105):rgb(49,39,75);
    /* Nevi organico: nucleo ovalado, placas suaves y apendices curvos. */
    ellipsoid(fb,x,1.02f+bob,z-lunge,0.43f*pulse,0.58f*pulse,0.38f,core);
    ellipsoid(fb,x,1.08f+bob,z-0.285f-lunge,0.25f,0.34f,0.16f,rgb(28,25,48));
    ellipsoid(fb,x,0.78f+bob,z-0.02f-lunge,0.28f,0.19f,0.27f,rgb(66,51,94));
    for(int i=0;i<5;i++){
        float a=(float)i*1.2566f+anim_time*0.72f;
        float wave=0.10f*sinf(anim_time*3.0f+(float)i);
        float ax=x+cosf(a)*(0.42f+wave);
        float ay=1.04f+bob+sinf(a)*0.46f;
        float az=z-lunge+sinf(a*1.7f)*0.12f;
        ellipsoid(fb,ax,ay,az,0.12f,0.22f,0.13f,rgb(66,51,94));
        ellipsoid(fb,ax+cosf(a)*0.10f,ay+0.15f,az,0.075f,0.14f,0.08f,rgb(82,61,111));
    }
    /* Ojos carmesi y pequenos brillos en el nucleo. */
    float blink=(sinf(anim_time*1.7f)>0.94f)?0.012f:0.045f;
    ellipsoid(fb,x-0.095f,1.12f+bob,z-0.425f-lunge,0.035f,blink,0.018f,rgb(245,85,91));
    ellipsoid(fb,x+0.095f,1.12f+bob,z-0.425f-lunge,0.035f,blink,0.018f,rgb(245,85,91));
    ellipsoid(fb,x,0.98f+bob,z-0.435f-lunge,0.035f,0.055f,0.018f,rgb(191,105,177));
}
static void draw_npcs(uint8_t *fb){
    /* Rutas cortas y cerradas por la plaza: peatones lejos de Aujean
       y de la ruta del nino de la mision. */
    float t=anim_time*0.16f;
    float a=sinf(t), b=cosf(t*0.82f+0.7f);
    float c=sinf(t*0.68f+2.0f), d=cosf(t*0.74f+1.3f);
    draw_npc(fb,-4.0f+1.15f*a,1.1f+0.35f*b,0.0f,rgb(73,105,145),rgb(91,57,48));
    draw_npc(fb,4.0f+1.05f*b,1.8f+0.30f*a,1.7f,rgb(151,83,76),rgb(220,179,91));
    draw_npc(fb,-5.8f+0.65f*c,-7.0f+0.45f*d,3.1f,rgb(87,132,104),rgb(65,49,43));
    draw_npc(fb,5.8f+0.55f*d,-7.2f+0.40f*c,4.4f,rgb(132,91,145),rgb(54,47,62));
    draw_npc(fb,2.8f+1.20f*sinf(t*0.55f+3.0f),5.0f+0.22f*cosf(t),5.2f,rgb(181,132,76),rgb(120,75,48));
}
static void plaza_scene(uint8_t *fb){
    float night=night_amount();
    float flicker=0.5f+0.5f*sinf(anim_time*0.31f);
    int glow=(int)(night*(0.72f+0.28f*flicker)*150.0f);
    Color side_glow=rgb(76+glow,111+(int)(glow*0.70f),119+(int)(glow*0.28f));
    /* Plaza de piedra y losas visibles, con canal a un costado. */
    box(fb,0.0f,-0.12f,-1.0f,22.0f,0.22f,19.0f,rgb(157,119,88));
    /* Nuevos callejones laterales: arcos, faroles bajos y adoquines. */
    for(int side=-1;side<=1;side+=2){
        float ax=(float)side*8.1f;
        box(fb,ax,0.0f,-5.8f,0.32f,2.9f,0.34f,rgb(119,88,83));
        box(fb,ax,2.75f,-5.8f,2.4f,0.28f,0.42f,rgb(151,111,93));
        box(fb,ax,0.0f,-8.0f,2.2f,0.08f,0.06f,rgb(196,153,112));
    }
    /* Anden y pequeno tranvia decorativo al fondo de la plaza. */
    box(fb,-6.6f,0.05f,-10.4f,4.8f,0.12f,1.4f,rgb(74,66,75));
    box(fb,-6.6f,0.72f,-10.4f,3.8f,1.25f,1.15f,rgb(112,91,126));
    box(fb,-6.6f,1.08f,-9.79f,2.8f,0.48f,0.06f,rgb(168,205,205));
    box(fb,-8.1f,0.10f,-10.4f,0.12f,0.10f,1.55f,rgb(42,39,49));
    box(fb,-5.1f,0.10f,-10.4f,0.12f,0.10f,1.55f,rgb(42,39,49));
    for(int i=-4;i<=4;i++){
        box(fb,(float)i*2.25f,0.012f,2.0f,0.035f,0.012f,8.0f,rgb(190,151,111));
        box(fb,(float)i*2.25f,0.014f,-5.0f,0.035f,0.012f,4.0f,rgb(190,151,111));
    }
    for(int z=-7;z<=5;z+=3)
        for(int x=-8;x<=8;x+=4)
            box(fb,(float)x,0.018f,(float)z,3.7f,0.012f,0.035f,rgb(185,143,104));
    /* Canal y muelle de piedra a la izquierda. */
    box(fb,-11.35f,-0.25f,-1.0f,2.0f,0.12f,20.0f,rgb(35,62,69));
    box(fb,-10.25f,0.12f,-1.0f,0.28f,0.42f,20.0f,rgb(91,66,55));
    for(int z=-9;z<=7;z+=2)
        box(fb,-9.95f,0.62f,(float)z,0.12f,0.95f,0.12f,rgb(67,52,45));
    /* Fuente circular central con agua y obelisco de piedra. */
    ellipsoid(fb,0.0f,0.24f,-3.0f,2.55f,0.34f,2.25f,rgb(105,77,63));
    ellipsoid(fb,0.0f,0.43f,-3.0f,2.12f,0.16f,1.86f,rgb(66,111,112));
    float ripple=0.045f+0.025f*sinf(anim_time*1.8f);
    ellipsoid(fb,0.20f,0.56f+ripple,-3.0f,1.42f,0.035f,1.22f,rgb(91,145,139));
    ellipsoid(fb,-0.34f,0.57f-ripple,-3.0f,0.82f,0.022f,0.68f,rgb(112,164,151));
    box(fb,0.0f,0.55f,-3.0f,0.72f,0.30f,0.72f,rgb(143,111,83));
    box(fb,0.0f,0.85f,-3.0f,0.48f,1.85f,0.48f,rgb(181,157,126));
    box(fb,0.0f,2.68f,-3.0f,0.34f,0.55f,0.34f,rgb(194,170,139));
    box(fb,0.0f,3.22f,-3.0f,0.18f,0.55f,0.18f,rgb(205,183,148));
    /* Escalinatas curvas aproximadas alrededor de la plaza. */
    for(int i=0;i<5;i++){
        float w=5.0f+(float)i*0.65f;        box(fb,0.0f,0.04f+(float)i*0.10f,-5.8f,w,0.12f,0.48f,rgb(174,132,96));
    }
    /* Bancos, faroles y puestos de mercado. */
    bench(fb,-4.2f,-1.0f); bench(fb,4.3f,-1.0f);
    bench(fb,-3.7f,3.5f); bench(fb,4.0f,3.5f);
    lamp(fb,-5.8f,-3.0f); lamp(fb,5.8f,-3.0f);
    market_stall(fb,-7.2f,-1.8f,rgb(145,72,62));
    market_stall(fb,7.0f,-1.4f,rgb(119,69,58));
    /* Detalles animados de la plaza: toldos y banderin al viento. */
    float breeze=sinf(anim_time*1.35f)*0.075f;
    box_lean(fb,-7.2f,1.82f,-1.8f,2.55f,0.10f,1.55f,breeze,rgb(145,72,62));
    box_lean(fb,7.0f,1.82f,-1.4f,2.55f,0.10f,1.55f,-breeze*0.85f,rgb(119,69,58));
    box(fb,-5.8f,2.82f,-3.0f,0.045f,0.48f,0.045f,rgb(82,62,54));
    box_lean(fb,-5.8f,2.62f,-3.0f,0.72f,0.26f,0.08f,breeze*1.8f,rgb(190,91,72));
    /* Kiosco abovedado a la izquierda. */
    box(fb,-7.0f,0.0f,-5.2f,2.4f,1.55f,2.1f,rgb(119,83,69));
    ellipsoid(fb,-7.0f,1.72f,-5.2f,1.28f,0.92f,1.15f,rgb(111,82,81));
    ellipsoid(fb,-7.0f,2.55f,-5.2f,0.18f,0.22f,0.18f,rgb(188,157,120));
    for(int i=-1;i<=1;i++){
        box(fb,-7.0f+(float)i*0.68f,0.25f,-4.12f,0.14f,1.2f,0.14f,rgb(202,171,135));
    }
    /* Fachadas del fondo, ventanas y pasarelas elevadas. */
    for(int i=0;i<7;i++){
        float x=-9.0f+(float)i*3.0f;
        float h=5.0f+(float)((i*3)%4)*0.75f;
        box(fb,x,0.0f,-10.0f,2.75f,h,1.8f,rgb(113,91,88));
        for(int j=0;j<2;j++){
            float pulse=0.65f+0.35f*sinf(anim_time*0.19f+(float)(i*3+j)*1.7f);
            int warmth=(int)((float)glow*pulse);
            Color pane=rgb(85+warmth,113+(int)(warmth*0.72f),112+(int)(warmth*0.30f));
            box(fb,x-0.62f+(float)j*1.24f,1.8f,-8.98f,0.48f,1.05f,0.08f,pane);
        }
        box(fb,x,h,-10.0f,2.95f,0.18f,2.0f,rgb(82,65,60));
    }
    box(fb,0.0f,4.0f,-8.8f,18.0f,0.22f,0.28f,rgb(88,69,58));
    /* Barandas y postes del paseo. */
    for(int x=-8;x<=8;x+=2){
        box(fb,(float)x,0.0f,6.8f,0.12f,0.82f,0.12f,rgb(76,57,47));
    }
    box(fb,0.0f,0.78f,6.8f,17.0f,0.12f,0.12f,rgb(91,66,52));

    /* Molduras, ventanas y balcones para dar escala a Hekseville. */
    for(int i=0;i<7;i++){
        float bx=-9.0f+(float)i*3.0f;
        float bh=5.0f+(float)((i*3)%4)*0.75f;
        Color trim=(i%2)?rgb(190,157,126):rgb(174,142,120);
        box(fb,bx,0.12f,-8.94f,2.82f,0.10f,0.12f,trim);
        box(fb,bx,bh*0.56f,-8.91f,2.80f,0.08f,0.12f,trim);
        for(int row=0;row<2;row++){
            float wy=1.05f+(float)row*1.72f;
            for(int col=0;col<2;col++){
                float wx=bx-0.62f+(float)col*1.24f;
                box(fb,wx,wy,-8.90f,0.58f,0.08f,0.14f,rgb(207,174,139));
                box(fb,wx,wy+0.52f,-8.90f,0.58f,0.08f,0.14f,rgb(207,174,139));
                box(fb,wx-0.25f,wy+0.26f,-8.90f,0.07f,0.52f,0.14f,rgb(207,174,139));
                box(fb,wx+0.25f,wy+0.26f,-8.90f,0.07f,0.52f,0.14f,rgb(207,174,139));
            }
        }
        box(fb,bx,3.15f,-8.72f,2.25f,0.10f,0.48f,rgb(105,75,65));
        for(int post=-2;post<=2;post++)
            box(fb,bx+(float)post*0.48f,3.36f,-8.54f,0.055f,0.34f,0.055f,rgb(190,157,126));
    }

    /* Pasarela elevada y pilares laterales de piedra. */
    box(fb,-9.35f,3.45f,-2.0f,0.42f,6.9f,0.62f,rgb(117,91,83));
    box(fb,9.35f,3.45f,-2.0f,0.42f,6.9f,0.62f,rgb(117,91,83));
    box(fb,0.0f,6.75f,-2.0f,18.8f,0.34f,0.62f,rgb(133,101,88));
    box(fb,0.0f,6.95f,-2.0f,18.2f,0.08f,0.72f,rgb(190,151,111));

    /* Volumen urbano lateral: fachadas escalonadas para enmarcar la plaza
       sin cerrar el campo de vision ni tapar a Kat. */
    for(int side=-1;side<=1;side+=2){
        for(int i=0;i<3;i++){
            float x=(float)side*(8.8f+(float)i*1.15f);
            float z=3.8f-(float)i*4.1f;
            float h=4.4f+(float)((i+1)%3)*1.15f;
            Color wall=(i%2)?rgb(139,104,91):rgb(158,119,96);
            Color trim=(i%2)?rgb(210,174,137):rgb(218,187,151);
            box(fb,x,h*0.5f,z,2.0f,h,1.65f,wall);
            box(fb,x,h+0.06f,z,2.18f,0.16f,1.78f,trim);
            for(int row=0;row<2;row++){
                float wy=1.25f+(float)row*1.55f;
                box(fb,x-0.48f,wy,z-0.84f,0.48f,0.78f,0.06f,side_glow);
                box(fb,x+0.48f,wy,z-0.84f,0.48f,0.78f,0.06f,side_glow);
                box(fb,x,wy+0.43f,z-0.90f,1.22f,0.10f,0.18f,trim);
                box(fb,x,wy-0.43f,z-0.90f,1.22f,0.10f,0.18f,trim);
            }
            box(fb,x,0.24f,z-0.92f,2.12f,0.18f,0.16f,rgb(91,66,57));
        }
    }
    /* Faroles colgantes y banderines para romper las masas lisas. */
    for(int i=0;i<4;i++){
        float x=-5.4f+(float)i*3.6f;
        box(fb,x,4.15f,-6.2f,0.07f,0.9f,0.07f,rgb(73,58,57));
        ellipsoid(fb,x,3.68f,-6.2f,0.16f,0.20f,0.16f,rgb(245,202,133));
    }

    /* Reflejos del canal: geometria minima, sin efectos costosos. */
    for(int z=-8;z<=6;z+=2){
        box(fb,-11.25f,-0.175f,(float)z,1.10f,0.018f,0.055f,rgb(92,151,153));
        box(fb,-10.92f,-0.165f,(float)z+0.55f,0.42f,0.014f,0.035f,rgb(135,174,164));
    }
}

static void wake_scene(uint8_t *fb){
    /* Basurero de Hekseville: suelo irregular, muros de contencion y chatarra acumulada. */
    box(fb,0.0f,-0.22f,-1.0f,19.0f,0.30f,21.0f,rgb(65,65,69));
    /* Borde de suelo reforzado: evita huecos visibles al acercarse a los limites. */
    box(fb,0.0f,-0.19f,8.95f,19.0f,0.22f,0.45f,rgb(76,72,74));
    box(fb,0.0f,-0.19f,-10.95f,19.0f,0.22f,0.45f,rgb(76,72,74));
    box(fb,-9.05f,0.0f,-1.95f,0.90f,5.5f,20.8f,rgb(79,75,78));
    box(fb,9.05f,0.0f,-1.95f,0.90f,5.5f,20.8f,rgb(84,77,78));
    /* Zocalos continuos y remates superiores para que ambos muros se lean completos. */
    box(fb,-8.58f,0.08f,-1.95f,0.10f,0.22f,20.4f,rgb(139,111,98));
    box(fb,8.58f,0.08f,-1.95f,0.10f,0.22f,20.4f,rgb(145,113,99));
    box(fb,-9.05f,5.48f,-1.95f,1.02f,0.12f,20.8f,rgb(113,91,88));
    box(fb,9.05f,5.48f,-1.95f,1.02f,0.12f,20.8f,rgb(119,94,88));
    box(fb,0.0f,4.7f,-8.8f,16.0f,0.42f,0.9f,rgb(72,67,73));
    /* Montones de escombros al fondo: hormigon, madera y metal oxidado. */
    ellipsoid(fb,-5.2f,0.38f,-5.2f,1.25f,0.62f,1.05f,rgb(91,84,79));
    ellipsoid(fb,-4.3f,0.42f,-5.5f,0.90f,0.55f,0.82f,rgb(111,91,76));
    box_lean(fb,-5.0f,0.35f,-4.4f,1.8f,0.18f,0.38f,-0.24f,rgb(117,79,57));
    box_lean(fb,-3.7f,0.25f,-5.0f,1.4f,0.16f,0.30f,0.38f,rgb(75,91,94));
    ellipsoid(fb,5.0f,0.38f,-6.2f,1.55f,0.65f,1.0f,rgb(83,80,77));
    ellipsoid(fb,4.1f,0.28f,-5.5f,0.85f,0.40f,0.70f,rgb(112,91,72));
    box_lean(fb,5.4f,0.18f,-4.8f,1.7f,0.16f,0.32f,-0.34f,rgb(91,103,101));
    /* Contenedor volcado y su tapa abollada. */
    box(fb,-5.8f,0.0f,-1.6f,2.0f,1.35f,1.35f,rgb(65,88,83));
    box(fb,-5.8f,1.34f,-1.6f,2.12f,0.12f,1.43f,rgb(48,66,65));
    box(fb,-6.78f,0.20f,-0.88f,0.10f,0.75f,0.08f,rgb(137,111,83));
    /* Sacos de basura reconocibles, agrupados junto al contenedor. */
    ellipsoid(fb,-4.0f,0.34f,-1.7f,0.43f,0.42f,0.40f,rgb(48,53,57));
    ellipsoid(fb,-3.55f,0.30f,-1.95f,0.38f,0.34f,0.36f,rgb(61,62,64));
    ellipsoid(fb,3.7f,0.34f,-3.5f,0.48f,0.43f,0.42f,rgb(48,53,57));
    ellipsoid(fb,4.25f,0.27f,-3.25f,0.38f,0.32f,0.34f,rgb(66,62,58));
    ellipsoid(fb,5.0f,0.28f,-2.8f,0.34f,0.30f,0.32f,rgb(52,58,57));
    /* Neumaticos, tubos y planchas rotas para romper la silueta limpia del lugar. */
    ellipsoid(fb,5.8f,0.22f,-1.0f,0.52f,0.22f,0.52f,rgb(38,39,42));
    ellipsoid(fb,5.8f,0.24f,-1.0f,0.27f,0.24f,0.27f,rgb(83,78,72));
    box_lean(fb,2.9f,0.12f,-5.0f,2.0f,0.10f,0.48f,0.20f,rgb(104,91,75));
    box_lean(fb,2.2f,0.18f,-4.65f,1.2f,0.12f,0.24f,-0.48f,rgb(76,91,94));
    box(fb,-1.9f,0.10f,-4.0f,0.18f,0.22f,1.35f,rgb(119,91,65));
    box(fb,-1.65f,0.10f,-3.8f,0.16f,0.16f,1.05f,rgb(87,100,99));
    /* Charcos oscuros y residuos pequeños alrededor de Kat. */
    ellipsoid(fb,3.0f,0.012f,-1.7f,0.90f,0.018f,0.48f,rgb(48,62,61));
    ellipsoid(fb,-2.4f,0.014f,2.0f,0.72f,0.018f,0.36f,rgb(55,65,62));
    box(fb,-1.8f,0.025f,1.8f,0.9f,0.035f,0.55f,rgb(151,128,99));
    box(fb,2.0f,0.03f,2.5f,0.65f,0.04f,0.42f,rgb(105,105,99));
    box(fb,4.8f,0.025f,0.8f,0.75f,0.035f,0.50f,rgb(137,116,91));
    /* Detalles de silueta: cables, placas dobladas y reflejos en metal mojado. */
    box_lean(fb,-6.9f,1.05f,1.2f,0.10f,2.1f,0.12f,-0.12f,rgb(120,105,91));
    box_lean(fb,6.65f,0.55f,2.0f,1.35f,0.10f,0.48f,0.16f,rgb(119,128,124));
    ellipsoid(fb,-5.75f,0.035f,3.1f,0.72f,0.022f,0.30f,rgb(76,82,78));
    ellipsoid(fb,5.25f,0.038f,3.6f,0.55f,0.020f,0.24f,rgb(82,86,80));
    /* Escalinata de Hekseville inspirada en su arquitectura del juego original:
       piedra envejecida, terrazas, barandas ornamentales y faroles calidos. */
    box(fb,-2.02f,0.78f,-6.42f,0.28f,1.08f,4.70f,rgb(111,91,82));
    box(fb, 2.02f,0.78f,-6.42f,0.28f,1.08f,4.70f,rgb(111,91,82));
    /* Zocalos y molduras de piedra en los laterales. */
    box(fb,-1.82f,0.28f,-6.40f,0.09f,0.12f,4.58f,rgb(157,130,105));
    box(fb, 1.82f,0.28f,-6.40f,0.09f,0.12f,4.58f,rgb(157,130,105));
    for(int step=0;step<10;step++){
        float z=-4.48f-(float)step*0.405f;
        float y=0.105f+(float)step*0.205f;
        Color tread=(step%2)?rgb(139,119,105):rgb(153,130,111);
        box(fb,0.0f,y,z,1.76f,0.14f,0.245f,tread);
        box(fb,0.0f,y-0.075f,z+0.105f,1.76f,0.055f,0.035f,rgb(91,76,69));
        /* Borde claro gastado, como piedra pulida por el paso. */
        box(fb,0.0f,y+0.071f,z-0.112f,1.64f,0.018f,0.025f,rgb(184,157,127));
    }
    /* Descansillo y plataforma superior conectada a la ciudad. */
    box(fb,0.0f,2.12f,-8.62f,2.55f,0.20f,0.92f,rgb(145,122,105));
    box(fb,0.0f,2.235f,-8.62f,2.46f,0.035f,0.86f,rgb(169,145,122));
    /* Barandas de hierro oscuro con postes de piedra en los extremos. */
    for(int rail=0;rail<2;rail++){
        float x=rail?1.18f:-1.18f;
        for(int post=0;post<6;post++){
            float z=-4.55f-(float)post*0.72f;
            float y=0.48f+(float)post*0.34f;
            box(fb,x,y,z,0.065f,0.43f,0.065f,rgb(65,62,60));
            box(fb,x,y+0.23f,z,0.13f,0.055f,0.13f,rgb(151,126,103));
        }
        box_lean(fb,x,1.22f,-6.38f,0.045f,0.045f,2.18f,0.0f,rgb(79,72,67));
        box(fb,x,0.34f,-4.55f,0.22f,0.34f,0.22f,rgb(137,111,91));
        box(fb,x,2.16f,-8.15f,0.22f,0.34f,0.22f,rgb(137,111,91));
    }
    /* Faroles clasicos de Hekseville en la entrada, luz ambar. */
    for(int lamp=0;lamp<2;lamp++){
        float x=lamp?1.72f:-1.72f;
        box(fb,x,2.48f,-8.10f,0.055f,0.55f,0.055f,rgb(58,55,54));
        box(fb,x,2.78f,-8.10f,0.20f,0.16f,0.16f,rgb(221,174,91));
        box(fb,x,2.91f,-8.10f,0.25f,0.045f,0.20f,rgb(66,61,57));
    }
    /* Arco de mamposteria sencillo: sin marquesina ni letreros modernos. */
    box(fb,0.0f,3.04f,-8.98f,2.35f,0.18f,0.32f,rgb(118,94,81));
    box(fb,-1.12f,2.70f,-8.98f,0.16f,0.52f,0.30f,rgb(118,94,81));
    box(fb, 1.12f,2.70f,-8.98f,0.16f,0.52f,0.30f,rgb(118,94,81));
    /* Pequeños bloques decorativos en el arco. */
    for(int ornament=0;ornament<5;ornament++){
        float x=-0.80f+(float)ornament*0.40f;
        box(fb,x,3.17f,-8.78f,0.12f,0.055f,0.055f,rgb(174,142,112));
    }
    /* Kat y Dusty estaticos solo durante la cinematica; en juego se dibujan sus modelos animados. */
    if(cinematic){
    /* Kat sigue siendo la misma: solo cambia el escenario del despertar. */
    float rise=fminf(1.0f,(float)cinematic_frame/190.0f); rise=rise*rise*(3.0f-2.0f*rise);
    /* Kat pasa gradualmente de estar tendida a incorporarse al despertar. */
    float bodyY=0.20f+rise*0.42f;
    float torsoRise=rise*0.30f;
    ellipsoid(fb,-0.65f,bodyY+torsoRise,1.20f,
              0.28f,0.16f+rise*0.12f,0.62f-rise*0.20f,rgb(38,31,49));
    /* Brazos apoyados en el suelo al principio; se levantan con el torso. */
    ellipsoid(fb,-0.91f,bodyY-0.02f+rise*0.23f,1.02f-rise*0.10f,
              0.09f,0.10f,0.43f,rgb(38,31,49));
    ellipsoid(fb,-0.39f,bodyY-0.02f+rise*0.23f,1.02f-rise*0.10f,
              0.09f,0.10f,0.43f,rgb(38,31,49));
    float headY=bodyY+0.04f+rise*0.35f;
    float headZ=0.72f+rise*0.16f;
    ellipsoid(fb,-0.65f,headY,headZ,0.19f,0.19f,0.19f,rgb(237,190,160));
    /* Rostro visible tambien en la toma del despertar: ojos mirando hacia Dusty. */
    ellipsoid(fb,-0.715f,headY+0.025f,headZ-0.178f,0.022f,0.034f,0.012f,rgb(183,43,72));
    ellipsoid(fb,-0.585f,headY+0.025f,headZ-0.178f,0.022f,0.034f,0.012f,rgb(183,43,72));
    ellipsoid(fb,-0.65f,headY-0.055f,headZ-0.187f,0.022f,0.009f,0.008f,rgb(137,65,78));
    ellipsoid(fb,-0.80f,headY+0.16f,headZ+0.055f,0.19f,0.08f,0.19f,rgb(230,177,73));
    ellipsoid(fb,-0.85f,bodyY-0.08f+rise*0.10f,1.65f-rise*0.20f,
              0.10f,0.09f,0.42f,rgb(230,177,73));
    float approach=fminf(1.0f,(float)cinematic_frame/250.0f);
    float catX=2.5f-1.7f*approach, catZ=0.25f+0.45f*approach;
    float catBob=0.06f*sinf((float)cinematic_frame*0.06f);
    ellipsoid(fb,catX,0.48f+catBob,catZ,0.28f,0.18f,0.25f,rgb(39,34,59));
    ellipsoid(fb,catX,0.68f+catBob,catZ-0.06f,0.17f,0.16f,0.16f,rgb(55,48,78));
    ellipsoid(fb,catX-0.12f,0.86f+catBob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
    ellipsoid(fb,catX+0.12f,0.86f+catBob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
    ellipsoid(fb,catX+0.27f,0.50f+catBob,catZ+0.20f,0.22f,0.055f,0.06f,rgb(54,45,76));
    /* Dusty comienza a emitir luz cuando se acerca a Kat. */
    if(cinematic_frame>175){
        float glow=0.5f+0.5f*sinf((float)cinematic_frame*0.075f);
        Color aura=rgb(45+(int)(22*glow),48+(int)(30*glow),76+(int)(48*glow));
        ellipsoid(fb,catX,0.60f+catBob,catZ,0.43f+0.08f*glow,0.30f+0.05f*glow,0.40f,aura);
        /* Cuatro destellos ligeros: movimiento legible con menos coste que seis mallas. */
        for(int i=0;i<4;i++){
            float a=(float)i*1.5708f+(float)cinematic_frame*0.025f;
            float rr=0.50f+0.07f*sinf((float)cinematic_frame*0.04f+i);
            box(fb,catX+cosf(a)*rr,0.72f+catBob+sinf(a)*0.34f,catZ+sinf(a)*rr,
                0.055f,0.055f,0.055f,rgb(151,205,239));
        }
    }
    } else if(opening_stage==2){
        /* Dusty permanece visible al tomar el control; espera junto a Kat y
           conserva un pequeño movimiento de respiracion/cola. */
        float bob=0.035f*sinf(anim_time*2.8f);
        float catX=dusty_x, catZ=dusty_z;
        ellipsoid(fb,catX,0.43f+bob,catZ,0.28f,0.18f,0.25f,rgb(39,34,59));
        ellipsoid(fb,catX,0.63f+bob,catZ-0.06f,0.17f,0.16f,0.16f,rgb(55,48,78));
        ellipsoid(fb,catX-0.12f,0.81f+bob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
        ellipsoid(fb,catX+0.12f,0.81f+bob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
        ellipsoid(fb,catX+0.27f,0.45f+bob,catZ+0.20f,0.22f,0.055f,0.06f,rgb(54,45,76));
        float glow=0.5f+0.5f*sinf(anim_time*1.7f);
        ellipsoid(fb,catX,0.55f+bob,catZ,0.34f+0.035f*glow,0.23f,0.31f,
                  rgb(43+(int)(9*glow),47+(int)(15*glow),69+(int)(25*glow)));
    }
}
/* Decoracion ligera por zona: cada bloque de historia tiene silueta propia.
   Solo usa primitivas ya existentes para evitar dependencias y fallos de carga. */
static void draw_chapter_environment(uint8_t *fb){
    if(chapter_stage>=3 && chapter_stage<=9){
        /* Barrio antiguo: fachadas laterales, balcones y pasarela elevada. */
        for(int side=-1;side<=1;side+=2){
            float x=(float)side*8.0f;
            for(int i=0;i<3;i++){
                float z=2.6f-(float)i*5.1f;
                float hh=4.2f+(float)((i+1)%2)*1.1f;
                box(fb,x,0.0f,z,1.25f,hh,1.65f,
                    (i%2)?rgb(127,94,88):rgb(143,108,91));
                for(int floor=0;floor<2;floor++){
                    float wy=1.35f+(float)floor*1.65f;
                    box(fb,x-(float)side*0.66f,wy,z-0.34f,0.055f,0.72f,0.58f,rgb(71,91,103));
                    box(fb,x-(float)side*0.70f,wy-0.48f,z-0.34f,0.16f,0.08f,0.78f,rgb(190,151,116));
                }
                box(fb,x-(float)side*0.72f,2.45f,z,0.16f,0.08f,1.95f,rgb(92,69,62));
            }
            box(fb,x*0.78f,3.8f,-4.2f,0.12f,0.12f,4.8f,rgb(93,72,68));
        }
        box(fb,0.0f,4.7f,-8.7f,12.0f,0.18f,0.24f,rgb(105,79,72));
        for(int i=-2;i<=2;i++)
            box(fb,(float)i*2.2f,0.0f,5.7f,0.22f,1.65f,0.22f,rgb(119,89,76));
    }else if(chapter_stage>=10 && chapter_stage<=15){
        /* Sector residencial bajo tormenta: casas, tejados y calle agrietada. */
        box(fb,0.0f,-0.035f,-1.0f,18.0f,0.045f,17.0f,rgb(105,91,88));
        for(int side=-1;side<=1;side+=2){
            float x=(float)side*7.25f;
            for(int i=0;i<2;i++){
                float z=1.8f-(float)i*7.0f;
                box(fb,x,1.25f,z,1.35f,1.35f,1.55f,rgb(119,83,83));
                box_lean(fb,x,2.65f,z,1.55f,0.24f,1.82f,(float)side*0.08f,rgb(71,56,72));
                box(fb,x-(float)side*1.38f,1.0f,z-0.45f,0.06f,0.62f,0.48f,rgb(66,86,101));
                box(fb,x-(float)side*1.42f,0.55f,z-0.45f,0.12f,0.07f,0.58f,rgb(168,126,105));
            }
        }
        for(int i=0;i<7;i++){
            float x=-5.8f+(float)i*1.9f;
            box_lean(fb,x,0.035f,-6.0f+(float)(i%3)*1.1f,
                     0.34f,0.035f,0.12f,(float)(i%2?0.25f:-0.22f),rgb(91,78,78));
        }
    }else if(chapter_stage>=16){
        /* Umbral misterioso: ruinas, monolitos y luz violeta de bajo coste. */
        box(fb,0.0f,-0.045f,-1.0f,18.0f,0.06f,18.0f,rgb(65,57,78));
        for(int side=-1;side<=1;side+=2){
            float x=7.2f+(float)side*2.0f;
            box(fb,x,1.55f,-8.65f,0.24f,1.55f,0.34f,rgb(91,69,111));
            box(fb,x,3.12f,-8.65f,0.48f,0.16f,0.48f,rgb(143,105,157));
            for(int i=0;i<3;i++){
                float z=-6.0f-(float)i*1.2f;
                box_lean(fb,(float)side*(5.8f+(float)i*0.35f),0.5f,z,
                         0.38f,0.72f,0.32f,(float)side*0.12f,rgb(78,65,94));
            }
        }
        ellipsoid(fb,7.2f,0.10f,-8.3f,2.1f,0.035f,1.1f,rgb(105,69,132));
        ellipsoid(fb,7.2f,0.13f,-8.3f,1.35f,0.025f,0.66f,rgb(151,91,169));
    }
}
/* Colision circular contra cajas: permite deslizar por los bordes sin atravesarlos. */
static void push_out_box(float *x,float *z,float cx,float cz,float hx,float hz,float radius){
    float qx=fmaxf(cx-hx,fminf(*x,cx+hx));
    float qz=fmaxf(cz-hz,fminf(*z,cz+hz));
    float dx=*x-qx,dz=*z-qz;
    float d2=dx*dx+dz*dz;
    if(d2>=radius*radius)return;
    if(d2>0.00001f){
        float d=sqrtf(d2),push=radius-d;
        *x+=dx/d*push; *z+=dz/d*push;
    }else{
        float left=fabsf(*x-(cx-hx)),right=fabsf((cx+hx)-*x);
        float back=fabsf(*z-(cz-hz)),front=fabsf((cz+hz)-*z);
        float m=fminf(fminf(left,right),fminf(back,front));
        if(m==left)*x=cx-hx-radius;
        else if(m==right)*x=cx+hx+radius;
        else if(m==back)*z=cz-hz-radius;
        else *z=cz+hz+radius;
    }
}
static void resolve_stage_collisions(void){
    if(player_y>2.25f)return; /* En vuelo Kat puede pasar por encima de obstaculos bajos. */
    const float r=0.27f;
    if(chapter_stage<=2){
        /* Contenedor y montones grandes del basurero. */
        push_out_box(&px,&pz,-5.8f,-1.6f,1.06f,0.72f,r);
        push_out_box(&px,&pz,-5.0f,-5.0f,1.15f,0.72f,r);
        push_out_box(&px,&pz,5.0f,-6.0f,1.30f,0.80f,r);
        /* Muros laterales de la escalera: el corredor central queda libre. */
        if(pz<-4.25f && pz>-8.95f){
            if(px<-1.78f){px=-1.78f;if(walk_vx<0)walk_vx=0;if(vx<0)vx=0;}
            if(px>1.78f){px=1.78f;if(walk_vx>0)walk_vx=0;if(vx>0)vx=0;}
        }
    }else if(chapter_stage>=3 && chapter_stage<=9){
        for(int side=-1;side<=1;side+=2){
            for(int i=0;i<3;i++){
                float z=2.6f-(float)i*5.1f;
                push_out_box(&px,&pz,(float)side*8.0f,z,0.66f,0.84f,r);
            }
        }
        push_out_box(&px,&pz,-7.0f,-5.2f,1.22f,1.12f,r);
        push_out_box(&px,&pz,-7.2f,-1.8f,1.25f,0.88f,r);
        push_out_box(&px,&pz,7.0f,-1.4f,1.20f,0.85f,r);
    }else if(chapter_stage>=10 && chapter_stage<=15){
        for(int side=-1;side<=1;side+=2){
            for(int i=0;i<2;i++){
                float z=1.8f-(float)i*7.0f;
                push_out_box(&px,&pz,(float)side*7.25f,z,0.72f,0.82f,r);
            }
        }
    }else{
        push_out_box(&px,&pz,-9.2f,-8.65f,0.24f,0.38f,r);
        push_out_box(&px,&pz,9.2f,-8.65f,0.24f,0.38f,r);
        for(int i=0;i<3;i++){
            float z=-6.0f-(float)i*1.2f;
            push_out_box(&px,&pz,-5.8f-(float)i*0.35f,z,0.40f,0.35f,r);
            push_out_box(&px,&pz,5.8f+(float)i*0.35f,z,0.40f,0.35f,r);
        }
    }
}
static void scene(uint8_t *fb,float eye){
    if(!fb)return;
    stereo_eye=eye;
    memset(fb,0,W*H*3);
    /* 0x7f llena cada profundidad con FLT_MAX sin un bucle de 96.000 escrituras. */
    memset(depthbuf,0x7f,sizeof(depthbuf));
    /* Cielo por filas: calcular el color una sola vez por linea, no por pixel. */
    for(int y=0;y<H;y++){
        float horizon=1.0f-(float)y/(float)H;
        int storm=(!cinematic && chapter_stage>=10);
        int wake_dump=(cinematic && opening_stage==1);
        uint8_t r=(uint8_t)(wake_dump?112.0f+24.0f*horizon:(cinematic?190.0f+35.0f*horizon:(storm?62.0f+15.0f*horizon:150.0f+20.0f*horizon)));
        uint8_t g=(uint8_t)(wake_dump?105.0f+22.0f*horizon:(cinematic?112.0f+42.0f*horizon:(storm?68.0f+17.0f*horizon:105.0f+24.0f*horizon)));
        uint8_t b=(uint8_t)(wake_dump?101.0f+20.0f*horizon:(cinematic?91.0f+48.0f*horizon:(storm?91.0f+24.0f*horizon:65.0f+30.0f*horizon)));
        for(int x=0;x<W;x++){
            int i=(x*H+(H-1-y))*3;
            fb[i]=b; fb[i+1]=g; fb[i+2]=r;
        }
    }
    /* Sol y nubes solo en exteriores: ahorra rasterizado en el basurero. */
    if(!(cinematic && opening_stage==1) && !(opening_stage==2 && chapter_stage<=3)){
        float night=night_amount();
        Color sun_color=rgb(246-(int)(night*85.0f),190-(int)(night*70.0f),132+(int)(night*38.0f));
        ellipsoid(fb,5.8f,8.0f,-18.0f,2.4f,2.4f,0.35f,sun_color);
        for(int c=0;c<5;c++){
            float drift=cinematic?sinf((float)cinematic_frame*0.008f+c)*0.45f:sinf(anim_time*0.018f+(float)c*0.9f)*0.72f;
            float cx=-10.0f+(float)c*5.0f+drift;
            ellipsoid(fb,cx,5.0f+(float)(c%2)*1.2f,-13.0f,2.4f,0.35f,0.65f,rgb(218,190,184));
            ellipsoid(fb,cx+1.3f,5.15f+(float)(c%2)*1.2f,-13.1f,1.8f,0.28f,0.58f,rgb(226,199,190));
        }
    }
    /* Silueta lejana solo en exteriores: en el basurero queda oculta y no se rasteriza. */
    if(!(cinematic && opening_stage==1) && !(opening_stage==2 && !dumpster_exit)){
    for(int i=0;i<11;i++){
        float bx=-17.0f+(float)i*3.4f;
        float bh=3.0f+(float)((i*7)%5)*1.35f;
        box(fb,bx,0.0f,-15.5f,2.5f,bh,2.0f,rgb(120,105,135));
        box(fb,bx, bh,-15.5f,0.35f,0.8f,0.35f,rgb(185,151,132));
    }
    }
    if(cinematic && opening_stage==0){
        /* Plataforma flotante bajo la manzana, vista durante la caida. */
        box(fb,-0.25f,-0.12f,1.2f,3.2f,0.18f,2.8f,rgb(102,91,120));
        /* Fruto suave y redondeado con giro continuo durante la caida. */
        draw_opening_apple(fb,apple_y,cinematic_frame);
        /* Particulas doradas que acompañan la caida. */
        for(int i=0;i<14;i++){
            float a=(float)i*0.449f+(float)cinematic_frame*0.025f;
            float r=0.72f+0.16f*sinf((float)cinematic_frame*0.04f+(float)i);
            float sx=-0.25f+cosf(a)*r;
            float sy=apple_y+sinf(a)*r;
            float sz=1.2f+sinf(a*1.7f)*0.52f;
            box(fb,sx,sy,sz,0.045f,0.045f,0.045f,rgb(255,218,151));
        }
    }
    if(cinematic && opening_stage==0){
        /* Silueta simple de la ciudad durante la cinematica de la manzana. */
        box(fb,0,-0.45f,0,24,0.7f,24,rgb(83,91,111));
        for(int i=-3;i<=3;i++){
            box(fb,(float)i*4,0.0f,-8,2.8f,4.5f,2.8f,rgb(111,119,143));
            box(fb,(float)i*4+1.1f,4.5f,-8,0.45f,0.25f,0.45f,rgb(211,180,111));
        }
        box(fb,-7,0,-2,3,6,3,rgb(120,106,137));
        box(fb,7,0,-4,3,7,3,rgb(104,119,146));
        box(fb,-10,0,5,3,3,3,rgb(132,116,142));
    } else if(cinematic && opening_stage==1){
        wake_scene(fb);
    } else if(opening_stage==2 && !dumpster_exit){
        /* El basurero permanece activo hasta cruzar realmente las escaleras.
           No dependemos del numero de dialogo/etapa para cambiar de escenario. */
        wake_scene(fb);
    } else {
        plaza_scene(fb);
        draw_chapter_environment(fb);
        draw_npcs(fb);
        draw_family_home(fb);
        draw_fallen_home(fb);
        draw_giant_hand(fb);
        draw_mystery_door(fb);
        if(chapter_stage<16)draw_old_man(fb);
        if(chapter_stage>=12)draw_child(fb);
        draw_navi(fb);
        /* Dusty acompana a Kat tambien fuera del basurero. */
        if(opening_stage==2){
            float bob=0.035f*sinf(anim_time*2.8f);
            float glow=0.5f+0.5f*sinf(anim_time*1.7f);
            ellipsoid(fb,dusty_x,0.43f+bob,dusty_z,0.28f,0.18f,0.25f,rgb(39,34,59));
            ellipsoid(fb,dusty_x,0.63f+bob,dusty_z-0.06f,0.17f,0.16f,0.16f,rgb(55,48,78));
            ellipsoid(fb,dusty_x-0.12f,0.81f+bob,dusty_z-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
            ellipsoid(fb,dusty_x+0.12f,0.81f+bob,dusty_z-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
            ellipsoid(fb,dusty_x+0.27f,0.45f+bob,dusty_z+0.20f,0.22f,0.055f,0.06f,rgb(54,45,76));
            ellipsoid(fb,dusty_x,0.55f+bob,dusty_z,0.34f+0.035f*glow,0.23f,0.31f,rgb(43+(int)(9*glow),47+(int)(15*glow),69+(int)(25*glow)));
        }
        if(chapter_stage==10 && navi_hp>0 && nevi_hit_flash>0.01f){
            float pulse=0.78f+0.22f*sinf(anim_time*20.0f);
            ellipsoid(fb,nevi_x,1.05f,nevi_z,0.66f*pulse,0.58f*pulse,0.66f*pulse,rgb(239,119,190));
        }
    }
    if(!cinematic){
    /* Destello breve de gravedad alrededor de Kat y onda al aterrizar. */
    if(gravity_flash>0.01f){
        float pulse=0.55f+gravity_flash*0.55f;
        ellipsoid(fb,px,player_y+0.9f,pz,0.58f*pulse,0.10f,0.58f*pulse,rgb(205,104,176));
    }
    /* Estela rosa compacta durante el impulso: una sola malla para cuidar FPS. */
    if(gravity && (fabsf(vx)+fabsf(vy)+fabsf(vz)>0.012f)){
        float trail_x=px-vx*7.0f, trail_y=player_y-vy*7.0f+0.72f, trail_z=pz-vz*7.0f;
        ellipsoid(fb,trail_x,trail_y,trail_z,0.16f,0.22f,0.16f,rgb(221,112,184));
    }
    if(landing_flash>0.01f){
        float spread=(1.0f-landing_flash)*1.35f+0.25f;
        /* Dos ondas concentricas dan peso al aterrizaje sin mallas costosas. */
        ellipsoid(fb,px,0.035f,pz,spread,0.025f,spread,rgb(224,166,196));
        ellipsoid(fb,px,0.045f,pz,spread*0.62f,0.018f,spread*0.62f,rgb(244,184,218));
    }
    /* Explosión pequeña al absorber un cristal: ocho fragmentos rosas y un halo. */
    if(crystal_pickup_flash>0.01f){
        float t=1.0f-crystal_pickup_flash;
        float radius=0.18f+t*0.72f;
        ellipsoid(fb,crystal_pickup_x,1.15f,crystal_pickup_z,
                  radius,0.035f,radius,rgb(255,171,220));
        for(int p=0;p<8;p++){
            float a=(float)p*0.785398f+t*0.45f;
            float bob=0.10f*sinf(anim_time*5.0f+(float)p);
            ellipsoid(fb,crystal_pickup_x+cosf(a)*radius,
                      1.15f+t*0.42f+bob,crystal_pickup_z+sinf(a)*radius,
                      0.045f,0.055f,0.045f,rgb(255,205,235));
        }
    }
    /* Cristales flotantes que marcan el punto de interés de la plaza. */
    for(int i=0;i<3;i++)if(!crystals[i]){
        float sx=-3.0f+(float)i*3.0f;
        float bob=0.18f*sinf(anim_time*2.0f+(float)i);
        /* Cristales gravitatorios rosas, con núcleo luminoso. */
        ellipsoid(fb,sx,1.15f+bob,-4.8f,0.22f,0.32f,0.22f,rgb(205,91,164));
        ellipsoid(fb,sx,1.15f+bob,-4.8f,0.10f,0.24f,0.10f,rgb(255,205,232));
        /* Destellos orbitales discretos alrededor de cada cristal. */
        for(int p=0;p<2;p++){
            float a=anim_time*2.2f+(float)i*1.7f+(float)p*PI;
            float rr=0.31f+0.035f*sinf(anim_time*3.0f+(float)i);
            box(fb,sx+cosf(a)*rr,1.15f+bob+sinf(a)*0.38f,-4.8f+sinf(a)*rr,
                0.045f,0.045f,0.045f,rgb(255,220,242));
        }
    }
    /* Kat: modelo low-poly mas definido, inspirado en su atuendo original.
       El pelo y la bufanda reaccionan al movimiento para dar silueta dinamica. */
    float x=px, z=pz;
    float gait=gait_phase;
    float air=fminf(1.0f,player_y/2.0f);
    float momentum=sqrtf(vx*vx+vy*vy+vz*vz);
    float flight_target=fmaxf(air,(chapter_stage>=8 && gravity)?fminf(1.0f,0.25f+momentum*18.0f):0.0f);
    /* Mezcla gradual entre caida libre y vuelo gravitatorio. */
    flight_pose_blend+=(flight_target-flight_pose_blend)*(flight_target>flight_pose_blend?0.13f:0.095f);
    float flight_pose=flight_pose_blend;
    /* Pose de vuelo: piernas relajadas y alternadas, brazos abiertos para estabilizar. */
    float flight_cycle=sinf(anim_time*2.6f);
    float legA=sinf(gait)*0.22f*move_amount*(1.0f-flight_pose)+(0.13f+flight_cycle*0.055f)*flight_pose;
    float legB=-sinf(gait)*0.22f*move_amount*(1.0f-flight_pose)+(0.13f-flight_cycle*0.055f)*flight_pose;
    float liftA=fmaxf(0.0f,cosf(gait))*0.11f*move_amount*(1.0f-flight_pose)+(0.075f+flight_cycle*0.025f)*flight_pose;
    float liftB=fmaxf(0.0f,-cosf(gait))*0.11f*move_amount*(1.0f-flight_pose)+(0.075f-flight_cycle*0.025f)*flight_pose;
    float armA=-legA*0.72f-(gravity?0.34f:0.12f)*flight_pose-flight_cycle*0.045f*flight_pose;
    float armB=-legB*0.72f-(gravity?0.34f:0.12f)*flight_pose+flight_cycle*0.045f*flight_pose;
    float idle_factor=1.0f-fmaxf(move_amount,flight_pose);
    float run_lean=move_amount*0.075f;
    float idle_breath=0.018f*sinf(anim_time*1.55f)*idle_factor;
    float idle_sway=0.035f*sinf(anim_time*1.1f)*idle_factor;
    float bob=(0.5f-0.5f*cosf(gait*2.0f))*0.070f*move_amount+0.035f*flight_pose+idle_breath;
    float ky=player_y+bob;
    float wind=sinf(anim_time*2.2f)*0.12f+fminf(0.14f,momentum*2.2f)+idle_sway+run_lean;
    /* El viento aumenta en vuelo y reacciona a la velocidad vertical. */
    float air_wind=flight_pose*(0.10f+fminf(0.20f,momentum*3.0f)+fabsf(vy)*1.8f);
    wind+=air_wind;
    /* Movimiento secundario independiente para mechones y bufanda. */
    float hair_sway=sinf(anim_time*2.8f+momentum*2.0f)*0.045f+wind*0.48f;
    float scarf_flutter=sinf(anim_time*4.1f+momentum*3.0f)*0.035f+wind*0.72f;
    Color hair=rgb(230,177,73), hairlight=rgb(250,211,125);
    Color suit=rgb(37,31,48), suitlight=rgb(68,48,65);
    Color red=rgb(170,38,58), gold=rgb(208,157,75);
    /* Piernas, botas altas y detalles dorados. */
    kat_ellipsoid(fb,x-0.145f,ky+0.30f+liftA,z+legA,0.095f,0.29f,0.105f,rgb(42,35,48));
    kat_ellipsoid(fb,x+0.145f,ky+0.30f+liftB,z+legB,0.095f,0.29f,0.105f,rgb(42,35,48));
    kat_box(fb,x-0.145f,ky+0.045f+liftA,z-0.025f+legA,0.19f,0.12f,0.27f,suit);
    kat_box(fb,x+0.145f,ky+0.045f+liftB,z-0.025f+legB,0.19f,0.12f,0.27f,suit);
    kat_box(fb,x-0.145f,ky+0.39f+liftA,z-0.015f+legA,0.19f,0.055f,0.22f,gold);
    kat_box(fb,x+0.145f,ky+0.39f+liftB,z-0.015f+legB,0.19f,0.055f,0.22f,gold);
    /* Cadera, traje negro ajustado, panel frontal y cinturones. */
    kat_ellipsoid(fb,x,ky+0.58f,z,0.265f,0.22f,0.19f,suit);
    kat_ellipsoid(fb,x,ky+0.70f,z-0.015f,0.245f,0.105f,0.205f,red);
    kat_ellipsoid(fb,x,ky+0.77f,z-0.02f,0.255f,0.055f,0.215f,gold);
    kat_ellipsoid(fb,x,ky+0.91f,z,0.215f,0.28f,0.18f,suit);
    kat_ellipsoid(fb,x,ky+0.91f,z-0.15f,0.13f,0.19f,0.055f,suitlight);
    kat_ellipsoid(fb,x,ky+0.84f,z-0.205f,0.07f,0.045f,0.025f,gold);
    /* Hombros, brazos y guantes oscuros con brazaletes. */
    kat_ellipsoid(fb,x-0.29f,ky+0.94f,z+armA*0.45f,0.095f,0.13f,0.11f,red);
    kat_ellipsoid(fb,x+0.29f,ky+0.94f,z+armB*0.45f,0.095f,0.13f,0.11f,red);
    kat_ellipsoid(fb,x-0.34f,ky+0.72f,z+armA,0.085f,0.25f,0.09f,rgb(224,177,145));
    kat_ellipsoid(fb,x+0.34f,ky+0.72f,z+armB,0.085f,0.25f,0.09f,rgb(224,177,145));
    kat_ellipsoid(fb,x-0.35f,ky+0.49f,z+armA*1.35f,0.095f,0.11f,0.10f,suit);
    kat_ellipsoid(fb,x+0.35f,ky+0.49f,z+armB*1.35f,0.095f,0.11f,0.10f,suit);
    kat_box(fb,x-0.35f,ky+0.58f,z+armA*1.35f,0.19f,0.045f,0.18f,gold);
    kat_box(fb,x+0.35f,ky+0.58f,z+armB*1.35f,0.19f,0.045f,0.18f,gold);
    /* Cuello alto y bufanda negra flotando hacia atras. */
    kat_ellipsoid(fb,x,ky+1.14f,z,0.10f,0.13f,0.10f,rgb(222,171,143));
    kat_box(fb,x,ky+1.10f,z+0.11f,0.34f,0.13f,0.25f,rgb(27,25,39));
    kat_ellipsoid(fb,x-0.22f-wind,ky+1.06f+scarf_flutter,z+0.43f,0.22f,0.07f,0.48f,rgb(29,26,43));
    kat_ellipsoid(fb,x+0.10f-wind*1.3f,ky+1.00f-scarf_flutter*0.7f,z+0.62f+hair_sway,0.15f,0.055f,0.42f,rgb(43,34,52));
    /* Rostro, ojos rojos, flequillo y melena larga rubia. */
    kat_ellipsoid(fb,x,ky+1.39f,z,0.205f,0.255f,0.185f,rgb(241,198,174));
    /* El flequillo queda elevado y hacia atras para no tapar los ojos. */
    kat_ellipsoid(fb,x,ky+1.58f,z+0.105f,0.235f,0.145f,0.145f,hair);
    kat_ellipsoid(fb,x-0.17f,ky+1.35f,z+0.035f,0.065f,0.34f,0.095f,hair);
    kat_ellipsoid(fb,x+0.17f,ky+1.35f,z+0.035f,0.065f,0.34f,0.095f,hair);
    kat_ellipsoid(fb,x-0.12f,ky+1.65f,z-0.045f,0.11f,0.13f,0.12f,hairlight);
    kat_ellipsoid(fb,x+0.08f,ky+1.64f,z-0.055f,0.11f,0.13f,0.12f,hairlight);
    /* Mechones traseros largos, separados para que se lean como cabello. */
    kat_ellipsoid(fb,x-0.24f-wind,ky+1.18f+hair_sway*0.55f,z+0.29f+hair_sway,0.10f,0.14f,0.60f,hair);
    kat_ellipsoid(fb,x+0.22f-wind,ky+1.16f-hair_sway*0.45f,z+0.31f-hair_sway*0.65f,0.10f,0.13f,0.57f,hair);
    kat_ellipsoid(fb,x-0.12f-wind*1.4f,ky+1.06f+hair_sway,z+0.70f+hair_sway*1.35f,0.085f,0.10f,0.53f,hairlight);
    /* Diadema oscura y ojos visibles en la cara frontal (-Z). */
    kat_ellipsoid(fb,x,ky+1.70f,z-0.015f,0.20f,0.045f,0.13f,rgb(35,29,43));
    /* Mirada contextual: se calcula antes de dibujar iris y pupilas. */
    float glance=idle_factor>0.72f ? 0.030f*sinf(anim_time*0.48f) : 0.0f;
    /* Ojos anime redondeados: blanco, iris carmesi, pupila y brillo. */
    kat_ellipsoid(fb,x-0.075f,ky+1.405f,z-0.181f,0.043f,0.060f,0.018f,rgb(255,239,230));
    kat_ellipsoid(fb,x+0.075f,ky+1.405f,z-0.181f,0.043f,0.060f,0.018f,rgb(255,239,230));
    kat_ellipsoid(fb,x-0.075f+glance,ky+1.400f,z-0.194f,0.026f,0.046f,0.012f,rgb(183,43,72));
    kat_ellipsoid(fb,x+0.075f+glance,ky+1.400f,z-0.194f,0.026f,0.046f,0.012f,rgb(183,43,72));
    kat_ellipsoid(fb,x-0.075f+glance,ky+1.397f,z-0.203f,0.013f,0.034f,0.010f,rgb(48,31,43));
    kat_ellipsoid(fb,x+0.075f+glance,ky+1.397f,z-0.203f,0.013f,0.034f,0.010f,rgb(48,31,43));
    kat_ellipsoid(fb,x-0.086f+glance,ky+1.427f,z-0.211f,0.010f,0.014f,0.008f,rgb(255,255,245));
    kat_ellipsoid(fb,x+0.064f+glance,ky+1.427f,z-0.211f,0.010f,0.014f,0.008f,rgb(255,255,245));
    /* Parpadeo breve y espaciado: se desactiva al moverse o volar. */
    /* Miradas breves a los lados cuando Kat descansa. */
    float blink_phase=fmodf(anim_time+0.35f,5.4f);
    if(idle_factor>0.72f && blink_phase<0.13f)
        kat_box(fb,x,ky+1.402f,z-0.228f,0.205f,0.060f,0.025f,rgb(241,198,174));
    /* Cejas suaves, pestañas superiores y rubor discreto. */
    kat_box(fb,x-0.078f,ky+1.462f,z-0.205f,0.078f,0.014f,0.012f,rgb(91,57,58));
    kat_box(fb,x+0.078f,ky+1.462f,z-0.205f,0.078f,0.014f,0.012f,rgb(91,57,58));
    kat_box(fb,x-0.075f,ky+1.452f,z-0.216f,0.082f,0.012f,0.010f,rgb(55,39,48));
    kat_box(fb,x+0.075f,ky+1.452f,z-0.216f,0.082f,0.012f,0.010f,rgb(55,39,48));
    kat_ellipsoid(fb,x-0.135f,ky+1.365f,z-0.178f,0.045f,0.020f,0.012f,rgb(226,139,139));
    kat_ellipsoid(fb,x+0.135f,ky+1.365f,z-0.178f,0.045f,0.020f,0.012f,rgb(226,139,139));
    /* Mechones laterales finos que enmarcan el rostro. */
    kat_ellipsoid(fb,x-0.205f-wind*0.35f,ky+1.29f,z-0.105f,0.045f,0.22f,0.055f,hairlight);
    kat_ellipsoid(fb,x+0.205f-wind*0.35f,ky+1.29f,z-0.105f,0.045f,0.22f,0.055f,hair);
    /* Nariz y boca sutiles para que el rostro se lea a distancia. */
    kat_box(fb,x,ky+1.365f,z-0.190f,0.018f,0.018f,0.010f,rgb(208,139,126));
    kat_box(fb,x,ky+1.333f,z-0.190f,0.040f,0.010f,0.010f,rgb(137,65,78));
    /* Dusty: silueta felina mas definida, ojos luminosos y cola articulada.
       Se conserva intacto el modelo y la apariencia de Kat. */
    float dy=ky+0.25f+0.055f*sinf(anim_time*2.7f);
    float tail=sinf(anim_time*3.5f)*0.13f;
    float tail2=sinf(anim_time*3.5f+0.65f)*0.10f;
    Color dusty_shadow=rgb(24,22,39), dusty_mid=rgb(43,38,64), dusty_light=rgb(67,57,91);
    /* cuerpo compacto y pecho */
    kat_ellipsoid(fb,x+0.72f,dy,z+0.37f,0.25f,0.16f,0.22f,dusty_shadow);
    kat_ellipsoid(fb,x+0.70f,dy+0.035f,z+0.205f,0.15f,0.12f,0.10f,dusty_mid);
    /* cabeza y mejillas */
    kat_ellipsoid(fb,x+0.72f,dy+0.19f,z+0.29f,0.17f,0.16f,0.15f,dusty_mid);
    kat_ellipsoid(fb,x+0.62f,dy+0.145f,z+0.18f,0.075f,0.065f,0.07f,dusty_light);
    kat_ellipsoid(fb,x+0.82f,dy+0.145f,z+0.18f,0.075f,0.065f,0.07f,dusty_light);
    /* orejas triangulares construidas con segmentos de malla */
    kat_ellipsoid(fb,x+0.615f,dy+0.345f,z+0.31f,0.055f,0.13f,0.055f,dusty_shadow);
    kat_ellipsoid(fb,x+0.825f,dy+0.345f,z+0.31f,0.055f,0.13f,0.055f,dusty_shadow);
    kat_ellipsoid(fb,x+0.615f,dy+0.355f,z+0.255f,0.025f,0.075f,0.018f,rgb(119,83,111));
    kat_ellipsoid(fb,x+0.825f,dy+0.355f,z+0.255f,0.025f,0.075f,0.018f,rgb(119,83,111));
    /* ojos claros y pupilas oscuras orientadas hacia la camara */
    kat_ellipsoid(fb,x+0.665f,dy+0.205f,z+0.145f,0.043f,0.052f,0.025f,rgb(228,211,155));
    kat_ellipsoid(fb,x+0.775f,dy+0.205f,z+0.145f,0.043f,0.052f,0.025f,rgb(228,211,155));
    kat_ellipsoid(fb,x+0.670f,dy+0.205f,z+0.119f,0.014f,0.035f,0.012f,rgb(35,29,48));
    kat_ellipsoid(fb,x+0.780f,dy+0.205f,z+0.119f,0.014f,0.035f,0.012f,rgb(35,29,48));
    kat_ellipsoid(fb,x+0.72f,dy+0.115f,z+0.115f,0.025f,0.018f,0.018f,rgb(190,132,151));
    /* patas pequeñas visibles bajo el cuerpo */
    kat_ellipsoid(fb,x+0.59f,dy-0.105f,z+0.28f,0.055f,0.10f,0.06f,dusty_shadow);
    kat_ellipsoid(fb,x+0.84f,dy-0.105f,z+0.28f,0.055f,0.10f,0.06f,dusty_shadow);
    /* cola curvada en dos segmentos para dar movimiento */
    kat_ellipsoid(fb,x+0.94f+tail*0.4f,dy+0.015f,z+0.45f,0.14f,0.055f,0.06f,dusty_mid);
    kat_ellipsoid(fb,x+1.06f+tail,dy+0.075f+tail2,z+0.49f,0.12f,0.045f,0.05f,dusty_light);
    /* brillo tenue de gravedad alrededor de Dusty */
    if(gravity || opening_stage<2){
        for(int q=0;q<3;q++){
            float pulse=0.5f+0.5f*sinf(anim_time*3.2f+(float)q*2.1f);
            kat_ellipsoid(fb,x+0.48f+(float)q*0.23f,dy+0.42f+pulse*0.045f,z+0.30f,
                          0.018f,0.025f,0.018f,rgb(118,205,220));
        }
    }
    /* particulas de gravedad alrededor de Kat al activar el poder */
    if(gravity)for(int i=0;i<8;i++){
        float a=anim_time*2.2f+(float)i*0.785398f;
        float rr=0.52f+0.08f*sinf(anim_time*3.0f+(float)i);
        ellipsoid(fb,x+cosf(a)*rr,ky+0.65f+sinf(a*1.3f)*0.52f,z+sinf(a)*0.42f,
                  0.035f,0.045f,0.035f,rgb(111,220,238));
    }
    }
    /* Tormenta ligera durante el encuentro con la mano gigante.
       Trazos cortos y deterministas: efecto barato para el rasterizador de 3DS. */
    if(!cinematic && chapter_stage>=10 && chapter_stage<=11){
        for(int i=0;i<34;i++){
            int rx=(i*71+(int)(anim_time*37.0f))%W;
            int ry=(i*43+(int)(anim_time*61.0f))%H;
            Color rain=(i%3==0)?rgb(151,176,194):rgb(104,133,157);
            for(int k=0;k<4;k++)put(fb,rx-k/2,ry+k,rain);
        }
        /* Relampago breve y discreto en el horizonte, sin tapar la accion. */
        float bolt=sinf(anim_time*0.72f+1.1f);
        if(bolt>0.985f){
            for(int k=0;k<18;k++){
                int bx=286+(k/4)*2+((k%4)>1?2:0);
                int by=18+k*3;
                put(fb,bx,by,rgb(218,224,235));
                put(fb,bx+1,by+1,rgb(218,224,235));
            }
        }    }
    /* camino y marcas */
    for(int i=-2;i<=2;i++)box(fb,(float)i*1.8f,0.0f,3.0f,0.07f,0.015f,2.0f,rgb(204,191,168));
    if(cinematic){for(int y=0;y<10;y++)for(int x=0;x<W;x++)put(fb,x,y,rgb(13,12,20));for(int y=230;y<H;y++)for(int x=0;x<W;x++)put(fb,x,y,rgb(13,12,20));}
}
static void map_disc(uint8_t *fb,int w,int h,int cx,int cy,int r,Color c);
static void draw_text_any(uint8_t *fb,int w,int h,int x,int y,const char *s,Color c,int scale,int maxw);
static void pixel_any(uint8_t *fb,int w,int h,int x,int y,Color c);
static void hud(uint8_t *fb,const char *s){
    /* HUD compacto: objetivo, gravedad, cristales y altura. */
    for(int y=194;y<240;y++)for(int x=8;x<392;x++){
        int i=(x*H+y)*3; fb[i]=24;fb[i+1]=19;fb[i+2]=32;
    }
    for(int x=8;x<392;x++)put(fb,x,194,rgb(218,192,153));
    const char *goal="EXPLORE PLAZA";
    if(chapter_stage==1)goal="FOLLOW DUSTY TO STAIRS";
    else if(chapter_stage==2)goal="CLIMB THE STAIRS";
    else if(chapter_stage<=2)goal="EXPLORE PLAZA";
    else if(chapter_stage<=5)goal="FIND AUJEAN";
    else if(chapter_stage<=8)goal="LEARN GRAVITY";
    else if(chapter_stage<=11)goal="STOP THE NEVI";
    else if(chapter_stage<=12)goal="RESCUE EUGIE";
    else if(chapter_stage==15)goal="HOLD THE HOUSE WITH GRAVITY";
    else if(chapter_stage<=15)goal="RETURN TO AUJEAN";
    else if(chapter_stage<=17)goal="FIND THE MYSTERIOUS DOOR";
    else goal="CHAPTER COMPLETE";
    draw_text_any(fb,W,H,16,201,"HEKSEVILLE",rgb(255,225,183),1,100);
    draw_text_any(fb,W,H,130,201,goal,rgb(255,245,224),1,235);
    draw_text_any(fb,W,H,16,216,(chapter_stage>=8 && gravity)?"GRAVITY: ACTIVE":(chapter_stage<8?"GRAVITY: LOCKED":"GRAVITY: NORMAL"),
                  (chapter_stage>=8 && gravity)?rgb(111,220,238):rgb(205,194,177),1,130);
    /* Medidor de energia visible: lectura inmediata sin ocupar otra pantalla. */
    draw_text_any(fb,W,H,16,229,"ENERGY",rgb(205,220,224),1,42);
    int energy_bar=(int)(fmaxf(0.0f,fminf(100.0f,gravity_energy))*0.90f);
    for(int i=0;i<90;i++){
        Color ec=(i<energy_bar)?(gravity?rgb(111,220,238):rgb(190,151,205)):rgb(65,66,78);
        for(int yy=229;yy<234;yy++)put(fb,62+i,yy,ec);
    }
    draw_text_any(fb,W,H,178,216,"CRISTALES",rgb(255,205,230),1,65);
    for(int i=0;i<3;i++)map_disc(fb,W,H,244+i*13,220,3,
                  i<crystal_count?rgb(105,229,238):rgb(73,79,91));
    draw_text_any(fb,W,H,294,216,"ALT",rgb(220,205,180),1,22);
    int bar=(int)(fminf(7.0f,player_y)/7.0f*48.0f);
    for(int i=0;i<50;i++)put(fb,323+i,220,(i<bar)?rgb(111,220,238):rgb(65,66,78));
    (void)s;
}


static uint8_t glyph_row(char ch,int row){
    static const uint8_t g[26][5]={
      {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},
      {7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
      {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},
      {6,5,6,4,4},{2,5,5,3,1},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
      {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7}
    };
    if(ch>='a'&&ch<='z')ch=(char)(ch-'a'+'A');
    if(ch>='A'&&ch<='Z')return (uint8_t)(g[ch-'A'][row]);
    switch(ch){
      case ' ': return 0; case ':': return row==1||row==3?2:0;
      case '.': return row==4?2:0; case ',': return row==4?2:(row==3?1:0);
      case '?': {static const uint8_t q[5]={6,1,2,0,2};return q[row];}
      case '!': return row==0||row==1||row==2||row==4?2:0;
      case '-': return row==2?7:0;
      case '0': {static const uint8_t a[5]={7,5,5,5,7};return a[row];}
      case '1': {static const uint8_t a[5]={2,6,2,2,7};return a[row];}
      case '2': {static const uint8_t a[5]={6,1,2,4,7};return a[row];}
      case '3': {static const uint8_t a[5]={6,1,2,1,6};return a[row];}
      default:return 0;
    }
}
static void pixel_any(uint8_t *fb,int w,int h,int x,int y,Color c){
    /* Coordenadas logicas apaisadas; el framebuffer 3DS usa columnas de 240 px. */
    if(!fb||x<0||x>=w||y<0||y>=h||y>=240)return;
    int i=(x*240+(239-y))*3; fb[i]=c.b;fb[i+1]=c.g;fb[i+2]=c.r;
}
static void draw_text_any(uint8_t *fb,int w,int h,int x,int y,const char *s,Color c,int scale,int maxw){
    int ox=x;
    while(*s){
        if(*s==' '){x+=4*scale;s++;continue;}
        if(x-ox+4*scale>maxw){x=ox;y+=7*scale;}
        for(int ry=0;ry<5;ry++){
            uint8_t bits=glyph_row(*s,ry);
            for(int rx=0;rx<3;rx++)if(bits&(1<<(2-rx)))
                for(int sy=0;sy<scale;sy++)for(int sx=0;sx<scale;sx++)
                    pixel_any(fb,w,h,x+rx*scale+sx,y+ry*scale+sy,c);
        }
        x+=4*scale;s++;
    }
}
static void map_disc(uint8_t *fb,int w,int h,int cx,int cy,int r,Color c);
/* Dialogue portrait panel intentionally stays clean until real PNG assets
   and a tested image-decoding path are integrated. Never draw pixel-art
   stand-ins for the supplied character illustrations. */

static const char *dialogue_body(const char *s){const char *p=strchr(s,':');return p?(p[1]==' '?p+2:p+1):s;}
static const char *dialogue_name(int n){
    if(n==1)return "DUSTY"; if(n==2)return "AUJEAN"; if(n==3)return "EUGIE";
    if(n==4)return "NEVI"; if(n==5)return "TUTORIAL"; if(n==6)return "CAPITULO 1"; return "KAT";
}
static int dialogue_speaker(int n){
    if(n==1 || n==24 || n==27)return 1;
    if(n==25)return 6;
    if(n==6 || n==8 || n==20)return 2;
    if(n==16 || n==17)return 3;
    if(n==15)return 4;
    if(n==9 || n==10 || n==11 || n==13)return 5;
    return 0;
}
static void draw_dialogue_text(uint8_t *fb,const char *s,Color c){
    /* Caja de dialogo: envolver por palabras y limitar a tres lineas visibles. */
    const int left=98, right=375, top=207, bottom=227, advance=4, line_h=7;
    int x=left, y=top, lines=1;
    while(*s && lines<=3){
        if(*s==' '){ if(x>left && x+advance<=right)x+=advance; s++; continue; }
        if(*s=='\\n'){ s++; x=left; y+=line_h; lines++; continue; }
        const char *word=s;
        int count=0;
        while(word[count] && word[count]!=' ' && word[count]!='\\n')count++;
        int word_width=count*advance;
        if(x>left && x+word_width>right){ x=left; y+=line_h; lines++; if(lines>3)break; }
        /* Una palabra excepcionalmente larga se parte para no salir del globo. */
        for(int i=0;i<count && lines<=3;i++){
            if(x+3>right){x=left;y+=line_h;lines++;if(lines>3)break;}
            uint8_t ch=(uint8_t)word[i];
            for(int ry=0;ry<5;ry++){
                uint8_t bits=glyph_row(ch,ry);
                for(int rx=0;rx<3;rx++)if(bits&(1<<(2-rx))){
                    int px=x+rx, py=y+ry;
                    if(px>=left && px<right && py>=top && py<bottom)
                        pixel_any(fb,W,H,px,py,c);
                }
            }
            x+=advance;
        }
        s+=count;
    }
}
/* Retratos pixel-art 24x16, dibujados en bloques 2x2 para el LCD de 3DS. */
static void portrait_px(uint8_t *fb,int ox,int oy,int x,int y,int w,int h,Color c){
    for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)
        for(int sy=0;sy<2;sy++)for(int sx=0;sx<2;sx++)
            pixel_any(fb,W,H,ox+(x+xx)*2+sx,oy+(y+yy)*2+sy,c);
}
static void draw_pixel_portrait(uint8_t *fb,int speaker){
    const int ox=22, oy=195;
    Color ink=rgb(27,23,38), skin=rgb(239,190,165);
    Color hair=rgb(238,190,91), shine=rgb(255,220,137);
    /* Fondo en dos tonos, sin suavizado: cada bloque conserva bordes limpios. */
    portrait_px(fb,ox,oy,0,0,24,16,rgb(50,48,72));
    portrait_px(fb,ox,oy,0,11,24,5,rgb(72,63,87));
    if(speaker==1){ /* Dusty */
        portrait_px(fb,ox,oy,5,4,14,10,ink);
        portrait_px(fb,ox,oy,6,1,4,6,ink); portrait_px(fb,ox,oy,14,1,4,6,ink);
        portrait_px(fb,ox,oy,7,3,2,3,rgb(91,76,119));
        portrait_px(fb,ox,oy,15,3,2,3,rgb(91,76,119));
        portrait_px(fb,ox,oy,7,7,3,2,rgb(255,220,153));
        portrait_px(fb,ox,oy,14,7,3,2,rgb(255,220,153));
        portrait_px(fb,ox,oy,8,7,1,2,rgb(33,28,48));
        portrait_px(fb,ox,oy,15,7,1,2,rgb(33,28,48));
        portrait_px(fb,ox,oy,10,11,4,1,rgb(160,124,173));
    }else if(speaker==2 || speaker==3){ /* Aujean / Eugie */
        portrait_px(fb,ox,oy,5,3,14,12,ink);
        portrait_px(fb,ox,oy,7,4,10,8,skin);
        portrait_px(fb,ox,oy,6,2,12,3,speaker==2?rgb(206,207,194):rgb(113,77,55));
        portrait_px(fb,ox,oy,5,5,3,6,speaker==2?rgb(206,207,194):rgb(113,77,55));
        portrait_px(fb,ox,oy,16,5,3,6,speaker==2?rgb(206,207,194):rgb(113,77,55));
        portrait_px(fb,ox,oy,8,8,2,1,ink); portrait_px(fb,ox,oy,14,8,2,1,ink);
        portrait_px(fb,ox,oy,7,12,10,4,speaker==2?rgb(91,112,133):rgb(76,137,157));
        portrait_px(fb,ox,oy,10,10,4,1,rgb(177,93,103));
    }else if(speaker==4){ /* Nevi */
        portrait_px(fb,ox,oy,5,3,14,12,ink);
        portrait_px(fb,ox,oy,7,5,10,7,rgb(77,52,91));
        portrait_px(fb,ox,oy,8,7,3,2,rgb(244,75,132));
        portrait_px(fb,ox,oy,14,7,3,2,rgb(244,75,132));
        portrait_px(fb,ox,oy,9,7,1,2,rgb(255,210,230));
        portrait_px(fb,ox,oy,15,7,1,2,rgb(255,210,230));
        portrait_px(fb,ox,oy,9,12,6,3,rgb(112,69,125));
    }else{ /* Kat: cabello rubio, ojos carmesí y traje oscuro */
        portrait_px(fb,ox,oy,4,2,16,13,ink);
        portrait_px(fb,ox,oy,6,1,12,5,hair);
        portrait_px(fb,ox,oy,5,4,4,9,hair);
        portrait_px(fb,ox,oy,15,4,4,9,hair);
        portrait_px(fb,ox,oy,8,4,8,8,skin);
        portrait_px(fb,ox,oy,7,2,10,3,shine);
        portrait_px(fb,ox,oy,7,5,10,1,ink);
        portrait_px(fb,ox,oy,9,8,2,2,rgb(190,42,76));
        portrait_px(fb,ox,oy,14,8,2,2,rgb(190,42,76));
        portrait_px(fb,ox,oy,10,8,1,1,rgb(255,238,225));
        portrait_px(fb,ox,oy,15,8,1,1,rgb(255,238,225));
        portrait_px(fb,ox,oy,8,12,8,4,ink);
        portrait_px(fb,ox,oy,6,13,2,2,shine);
        portrait_px(fb,ox,oy,16,13,2,2,hair);
    }
    /* Marco interior fino para que el retrato no se mezcle con la viñeta. */
    for(int x=0;x<24;x++){portrait_px(fb,ox,oy,x,0,1,1,rgb(218,192,153));portrait_px(fb,ox,oy,x,15,1,1,rgb(218,192,153));}
}
static void draw_dialogue_top(uint8_t *fb){
    if(!dialogue || line<0 || line>=29)return;
    int who=dialogue_speaker(line);
    /* Viñeta inferior estilo comic: marco doble, trama y caja de diálogo. */
    for(int y=181;y<240;y++)for(int x=4;x<396;x++)
        pixel_any(fb,W,H,x,y,rgb(12,10,20));
    for(int y=184;y<238;y++)for(int x=7;x<393;x++)
        pixel_any(fb,W,H,x,y,rgb(245,237,218));
    for(int x=7;x<393;x++){
        pixel_any(fb,W,H,x,184,rgb(25,20,35));
        pixel_any(fb,W,H,x,185,rgb(25,20,35));
        pixel_any(fb,W,H,x,236,rgb(25,20,35));
        pixel_any(fb,W,H,x,237,rgb(25,20,35));
    }
    /* Trama de puntos tipo impresión en la franja izquierda. */
    for(int y=191;y<231;y+=5)for(int x=14;x<77;x+=5)
        pixel_any(fb,W,H,x,y,rgb(202,190,177));
    /* Cartela del personaje, sin inventar retratos. */
    for(int y=192;y<230;y++)for(int x=19;x<73;x++)
        pixel_any(fb,W,H,x,y,rgb(43,35,54));
    for(int y=195;y<227;y++)for(int x=22;x<70;x++)
        if(((x+y+line)%9)<2)pixel_any(fb,W,H,x,y,rgb(76,58,82));
    for(int x=19;x<73;x++){
        pixel_any(fb,W,H,x,192,rgb(218,192,153));
        pixel_any(fb,W,H,x,229,rgb(218,192,153));
    }
    /* Acento diagonal de viñeta y etiqueta del hablante. */
    for(int k=0;k<15;k++)for(int t=0;t<2;t++)
        pixel_any(fb,W,H,78+k,188+k/3+t,rgb(190,73,119));
    for(int y=190;y<200;y++)for(int x=91;x<205;x++)
        pixel_any(fb,W,H,x,y,rgb(38,30,48));
    draw_text_any(fb,W,H,98,192,dialogue_name(who),rgb(255,225,177),1,102);
    /* Globo claro con borde oscuro y pequeña cola. */
    for(int y=202;y<232;y++)for(int x=87;x<385;x++)
        pixel_any(fb,W,H,x,y,rgb(35,28,43));
    for(int y=204;y<230;y++)for(int x=89;x<383;x++)
        pixel_any(fb,W,H,x,y,rgb(255,250,235));
    for(int k=0;k<8;k++)for(int t=0;t<2;t++)
        pixel_any(fb,W,H,82+k,222-k+t,rgb(35,28,43));
    const char *body=dialogue_body(talk[line]); size_t len=strlen(body);
    size_t shown=(size_t)(dialogue_ticks); if(shown>len)shown=len;
    char visible[256]; if(shown>sizeof(visible)-1)shown=sizeof(visible)-1;
    memcpy(visible,body,shown); visible[shown]='\0';
    draw_dialogue_text(fb,visible,rgb(35,28,43));
    if(shown>=len && ((dialogue_ticks/24)&1)==0){
        pixel_any(fb,W,H,373,222,rgb(190,73,119));
        pixel_any(fb,W,H,374,223,rgb(190,73,119));
        pixel_any(fb,W,H,375,224,rgb(190,73,119));
    }
}
static void start_dialogue(int first,int last,int after_stage){
    /* Detener el impulso al entrar en una conversacion para que Kat no se deslice. */
    vx=0.0f; vz=0.0f; walk_vx=0.0f; walk_vz=0.0f; move_amount=0.0f;
    dialogue=true;line=first;dialogue_end=last;dialogue_after_stage=after_stage;dialogue_ticks=0;
}
static bool save_game(void);
static void advance_dialogue(void){
    if(!dialogue)return;
    size_t len=strlen(dialogue_body(talk[line]));
    if((size_t)(dialogue_ticks)<len){dialogue_ticks=(int)len;return;}
    if(line<dialogue_end){line++;dialogue_ticks=0;return;}
    dialogue=false;if(dialogue_after_stage>=0){chapter_stage=dialogue_after_stage;if(chapter_stage==18)save_game();}dialogue_after_stage=-1;dialogue_ticks=0;
}
static void map_pixel(uint8_t *fb,int w,int h,int x,int y,Color c){
    /* gfxGetFramebuffer entrega memoria column-major: stride vertical fijo 240. */
    if(!fb||x<0||x>=w||y<0||y>=h||y>=240)return;
    int i=(x*240+(239-y))*3; fb[i]=c.b; fb[i+1]=c.g; fb[i+2]=c.r;
}
static void map_rect(uint8_t *fb,int w,int h,int x,int y,int rw,int rh,Color c){
    for(int xx=x;xx<x+rw;xx++)for(int yy=y;yy<y+rh;yy++)map_pixel(fb,w,h,xx,yy,c);
}
static void map_disc(uint8_t *fb,int w,int h,int cx,int cy,int r,Color c){
    for(int x=-r;x<=r;x++)for(int y=-r;y<=r;y++)if(x*x+y*y<=r*r)map_pixel(fb,w,h,cx+x,cy+y,c);
}
static int map_sx(int x,int w){ return (int)((float)x*(float)w/320.0f); }
static int map_sy(int y,int h){ return (int)((float)y*(float)h/240.0f); }
static int map_sr(int r,int w,int h){
    int rw=(int)((float)r*(float)w/320.0f);
    int rh=(int)((float)r*(float)h/240.0f);
    int out=rw<rh?rw:rh;
    return out<1?1:out;
}
static void map_rect_ref(uint8_t *fb,int w,int h,int x,int y,int rw,int rh,Color c){
    int x0=map_sx(x,w),y0=map_sy(y,h);
    int x1=map_sx(x+rw,w),y1=map_sy(y+rh,h);
    map_rect(fb,w,h,x0,y0,x1-x0,y1-y0,c);
}
static void map_disc_ref(uint8_t *fb,int w,int h,int x,int y,int r,Color c){
    map_disc(fb,w,h,map_sx(x,w),map_sy(y,h),map_sr(r,w,h),c);
}
static int world_map_x(float x,int w){
    float t=(x+9.0f)/18.0f;
    if(t<0.0f)t=0.0f;if(t>1.0f)t=1.0f;
    return map_sx(24+(int)(t*272.0f),w);
}
static int world_map_y(float z,int h){
    float t=(6.0f-z)/17.0f;
    if(t<0.0f)t=0.0f;if(t>1.0f)t=1.0f;
    return map_sy(30+(int)(t*180.0f),h);
}
static void map_world_rect(uint8_t *fb,int w,int h,float x0,float z0,float x1,float z1,Color c){
    int ax=world_map_x(x0,w), bx=world_map_x(x1,w);
    int ay=world_map_y(z0,h), by=world_map_y(z1,h);
    if(bx<ax){int t=ax;ax=bx;bx=t;}
    if(by<ay){int t=ay;ay=by;by=t;}
    map_rect(fb,w,h,ax,ay,bx-ax+1,by-ay+1,c);
}
static void draw_map(void){
    u16 w=0,h=0;
    uint8_t *fb=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&w,&h);
    if(!fb)return; w=320; h=240;
    map_rect(fb,w,h,0,0,(int)w,(int)h,rgb(25,32,45));
    /* Marco y limites del area jugable: coordenadas ligadas al mundo real. */
    map_rect_ref(fb,w,h,19,25,282,190,rgb(70,78,88));
    map_rect_ref(fb,w,h,22,28,276,184,rgb(37,47,59));
    if(chapter_stage<=2){
        /* Basurero: patio cerrado, muros y escalera que coincide con el escenario. */
        map_world_rect(fb,w,h,-8.05f,6.0f,8.05f,5.65f,rgb(104,112,119));
        map_world_rect(fb,w,h,-8.05f,-9.35f,8.05f,-11.0f,rgb(104,112,119));
        map_world_rect(fb,w,h,-8.05f,5.65f,-7.72f,-9.35f,rgb(104,112,119));
        map_world_rect(fb,w,h,7.72f,5.65f,8.05f,-9.35f,rgb(104,112,119));
        map_world_rect(fb,w,h,-3.0f,2.0f,3.0f,-1.1f,rgb(91,75,68));
        map_world_rect(fb,w,h,-2.5f,-3.8f,2.5f,-8.4f,rgb(83,91,101));
        for(int i=0;i<10;i++){
            float z=-4.48f-(float)i*0.405f;
            map_world_rect(fb,w,h,-2.5f,z+0.08f,2.5f,z-0.08f,rgb(204,177,139));
        }
        map_disc_ref(fb,w,h,160,93,8,rgb(191,135,103));
        draw_text_any(fb,w,h,map_sx(112,w),map_sy(54,h),"BASURERO",rgb(239,218,192),1,80);
        draw_text_any(fb,w,h,map_sx(128,w),map_sy(177,h),"ESCALERAS",rgb(255,225,183),1,75);
    }else{
        /* Hekseville: calles, manzanas y plaza central diferenciadas. */
        map_world_rect(fb,w,h,-9.0f,6.0f,9.0f,5.25f,rgb(91,101,108));
        map_world_rect(fb,w,h,-9.0f,-10.0f,9.0f,-11.0f,rgb(91,101,108));
        map_world_rect(fb,w,h,-9.0f,5.25f,-8.1f,-10.0f,rgb(91,101,108));
        map_world_rect(fb,w,h,8.1f,5.25f,9.0f,-10.0f,rgb(91,101,108));
        map_world_rect(fb,w,h,-6.8f,3.6f,-3.6f,0.6f,rgb(111,91,79));
        map_world_rect(fb,w,h,3.6f,3.6f,6.8f,0.6f,rgb(111,91,79));
        map_world_rect(fb,w,h,-6.8f,-7.5f,-3.6f,-10.0f,rgb(111,91,79));
        map_world_rect(fb,w,h,3.6f,-7.5f,6.8f,-10.0f,rgb(111,91,79));
        map_world_rect(fb,w,h,-2.0f,3.8f,2.0f,-9.0f,rgb(67,82,91));
        map_world_rect(fb,w,h,-7.2f,-1.3f,7.2f,-2.2f,rgb(67,82,91));
        map_world_rect(fb,w,h,-3.6f,1.0f,3.6f,-7.0f,rgb(177,145,111));
        map_disc_ref(fb,w,h,160,120,25,rgb(104,133,132));
        map_disc_ref(fb,w,h,160,120,17,rgb(77,160,153));
        map_disc_ref(fb,w,h,160,120,5,rgb(164,216,205));
        draw_text_any(fb,w,h,map_sx(130,w),map_sy(79,h),"PLAZA",rgb(255,239,205),1,55);
        for(int i=0;i<3;i++)if(!crystals[i]){
            int cx=world_map_x(-3.0f+(float)i*3.0f,(int)w);
            int cy=world_map_y(-4.8f,(int)h);
            map_disc(fb,w,h,cx,cy,5,rgb(255,150,211));
            map_disc(fb,w,h,cx,cy,2,rgb(255,224,242));
        }
        if(chapter_stage>=12 && chapter_stage<=13){
            map_disc(fb,w,h,world_map_x(child_x,(int)w),world_map_y(child_z,(int)h),6,rgb(246,194,91));
        }else if(chapter_stage>=14 && chapter_stage<=15 && house_fall_progress<1.0f){
            map_disc(fb,w,h,world_map_x(4.15f,(int)w),world_map_y(-2.72f,(int)h),6,rgb(246,194,91));
        }else if(chapter_stage>=17){
            map_disc(fb,w,h,world_map_x(7.2f,(int)w),world_map_y(-8.8f,(int)h),6,rgb(174,137,235));
        }else if(mission>=1){
            map_disc(fb,w,h,world_map_x(0.0f,(int)w),world_map_y(-9.0f,(int)h),5,rgb(246,194,91));
        }
    }
    /* Kat y su orientacion usan exactamente la misma conversion que los hitos. */
    int kx=world_map_x(px,(int)w), ky=world_map_y(pz,(int)h);
    int marker=map_sr(6,(int)w,(int)h);
    map_disc(fb,(int)w,(int)h,kx,ky,marker+3,rgb(18,22,33));
    map_disc(fb,(int)w,(int)h,kx,ky,marker,rgb(255,238,177));
    float dx=sinf(yaw),dy=-cosf(yaw);
    for(int n=1;n<=13;n++){
        int tx=world_map_x(px+dx*(float)n*0.12f,(int)w);
        int ty=world_map_y(pz+dy*(float)n*0.12f,(int)h);
        map_pixel(fb,(int)w,(int)h,tx,ty,rgb(255,255,245));
    }
    map_rect_ref(fb,w,h,19,25,282,2,rgb(218,192,153));
    map_rect_ref(fb,w,h,19,213,282,2,rgb(218,192,153));
    map_rect_ref(fb,w,h,19,25,2,190,rgb(218,192,153));
    map_rect_ref(fb,w,h,299,25,2,190,rgb(218,192,153));
}
/* Vinetado suave de los planos cinematograficos. Se limita a los bordes
   para conservar legibles a Kat, Dusty y los dialogos; coste bajo en Old 3DS. */
static void cinematic_vignette(uint8_t *fb){
    if(!fb)return;
    for(int x=0;x<18;x++){
        int shade=12+(17-x)*2;
        int keep=255-shade;
        for(int y=14;y<226;y++){
            int left=(x*240+(239-y))*3;
            int right=((399-x)*240+(239-y))*3;
            for(int ch=0;ch<3;ch++){
                fb[left+ch]=(uint8_t)(((int)fb[left+ch]*keep)/255);
                fb[right+ch]=(uint8_t)(((int)fb[right+ch]*keep)/255);
            }
        }
    }
    for(int y=14;y<28;y++){
        int shade=8+(27-y);
        int keep=255-shade;
        for(int x=18;x<382;x++){
            int top=(x*240+(239-y))*3;
            int bottom=(x*240+(239-(239-y)))*3;
            for(int ch=0;ch<3;ch++){
                fb[top+ch]=(uint8_t)(((int)fb[top+ch]*keep)/255);
                fb[bottom+ch]=(uint8_t)(((int)fb[bottom+ch]*keep)/255);
            }
        }
    }
}
static void draw_eye(gfx3dSide_t side,float eye){
    u16 w=0,h=0; uint8_t *fb=gfxGetFramebuffer(GFX_TOP,side,&w,&h);
    if(fb){
        w=400;h=240;scene(fb,eye);
        if(!cinematic)hud(fb,gravity?"GRAVEDAD ALTERADA":"HEKSEVILLE");
        draw_dialogue_top(fb);
        if(cinematic){
            /* Letterbox discreto para dar lenguaje cinematografico a las escenas. */
            map_rect(fb,w,h,0,0,w,15,rgb(13,12,20));
            map_rect(fb,w,h,0,225,w,15,rgb(13,12,20));
            map_rect(fb,w,h,0,15,w,1,rgb(116,91,105));
            map_rect(fb,w,h,0,224,w,1,rgb(116,91,105));
            cinematic_vignette(fb);
        }
        /* Fundido cinematografico: oculta el corte entre la manzana y el despertar. */
        int fade=0;
        if(cinematic && opening_stage==0 && cinematic_frame>=490)
            fade=(cinematic_frame-490)*255/20;
        else if(cinematic && opening_stage==1 && cinematic_frame<24)
            fade=(24-cinematic_frame)*255/24;
        if(fade>255)fade=255;
        if(fade>0){
            int keep=255-fade;
            for(int p=0;p<W*H*3;p++)fb[p]=(uint8_t)(((int)fb[p]*keep)/255);
        }
    }
}
typedef struct {
    uint32_t magic,version;
    int chapter_stage,mission,navi_hp,crystal_count;
    float px,pz,player_y,vy,vx,vz,yaw,house_fall_progress,child_x,child_z;
    uint8_t crystals[3];
} SaveData;
static bool paused=false,save_exists=false,title_screen=true;
static int save_notice=0;
static int selected_slot=0;
static bool slot_exists[3]={false,false,false};
static char slot_path[64];
static const char *slot_file(int slot){
    snprintf(slot_path,sizeof(slot_path),"sdmc:/3ds/GravityRush3DS/slot%d.dat",slot+1);
    return slot_path;
}
static bool valid_save_file(const char *path){
    FILE *fp=fopen(path,"rb");
    if(!fp)return false;
    SaveData d={0};
    bool ok=fread(&d,sizeof(d),1,fp)==1;
    int extra=fgetc(fp);
    fclose(fp);
    if(!ok || extra!=EOF || d.magic!=0x47525333u || d.version!=1)return false;
    if(d.chapter_stage<0 || d.chapter_stage>18 || d.mission<0 || d.mission>3 ||
       d.navi_hp<0 || d.navi_hp>3 || d.crystal_count<0 || d.crystal_count>3)return false;
    if(!isfinite(d.px)||!isfinite(d.pz)||!isfinite(d.player_y)||!isfinite(d.vy)||
       !isfinite(d.vx)||!isfinite(d.vz)||!isfinite(d.yaw)||
       !isfinite(d.house_fall_progress)||!isfinite(d.child_x)||!isfinite(d.child_z))return false;
    if(d.px < -9.5f || d.px > 9.5f || d.pz < -11.5f || d.pz > 6.5f ||
       d.player_y < 0.0f || d.player_y > 7.5f || d.house_fall_progress < 0.0f ||
       d.house_fall_progress > 1.01f)return false;
    return true;
}
static void scan_slots(void){
    mkdir("sdmc:/3ds",0777);
    mkdir("sdmc:/3ds/GravityRush3DS",0777);
    save_exists=false;
    for(int i=0;i<3;i++){
        const char *path=slot_file(i);
        slot_exists[i]=valid_save_file(path);
        save_exists=save_exists||slot_exists[i];
    }
    /* Importacion unica del guardado antiguo a la ranura 1. */
    if(!save_exists && valid_save_file("sdmc:/3ds/GravityRush3DS/save.dat")){
        FILE *src=fopen("sdmc:/3ds/GravityRush3DS/save.dat","rb");
        FILE *dst=fopen(slot_file(0),"wb");
        if(src && dst){
            char buffer[256]; size_t n; bool ok=true;
            while((n=fread(buffer,1,sizeof(buffer),src))>0)
                if(fwrite(buffer,1,n,dst)!=n){ok=false;break;}
            if(ferror(src))ok=false;
            if(fclose(src)!=0)ok=false;
            if(fclose(dst)!=0)ok=false;
            if(ok)slot_exists[0]=save_exists=true;
        }else{
            if(src)fclose(src);
            if(dst)fclose(dst);
        }
    }
}
static int pause_page=0, pause_selection=0;
static int camera_sensitivity=2;
static bool invert_camera=false;
static bool save_game(void){
    mkdir("sdmc:/3ds",0777);
    mkdir("sdmc:/3ds/GravityRush3DS",0777);
    SaveData d={0};
    d.magic=0x47525333u; d.version=1;
    d.chapter_stage=chapter_stage; d.mission=mission; d.navi_hp=navi_hp;
    d.crystal_count=crystal_count;
    d.px=px; d.pz=pz; d.player_y=player_y; d.vy=vy; d.vx=vx; d.vz=vz; d.yaw=yaw;
    d.house_fall_progress=house_fall_progress; d.child_x=child_x; d.child_z=child_z;
    for(int i=0;i<3;i++)d.crystals[i]=(uint8_t)crystals[i];
    char path[64],temp[80],backup[80];
    snprintf(path,sizeof(path),"sdmc:/3ds/GravityRush3DS/slot%d.dat",selected_slot+1);
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    snprintf(backup,sizeof(backup),"%s.bak",path);
    FILE *fp=fopen(temp,"wb");
    if(!fp)return false;
    bool ok=fwrite(&d,sizeof(d),1,fp)==1;
    if(fflush(fp)!=0)ok=false;
    if(fclose(fp)!=0)ok=false;
    if(!ok){remove(temp);return false;}
    bool had_old=false;
    FILE *old=fopen(path,"rb");
    if(old){
        fclose(old);
        remove(backup);
        if(rename(path,backup)!=0){remove(temp);return false;}
        had_old=true;
    }
    if(rename(temp,path)!=0){
        if(had_old)rename(backup,path);
        remove(temp);
        return false;
    }
    if(had_old)remove(backup);
    slot_exists[selected_slot]=true;
    save_exists=true;
    return true;
}
static bool load_game(void){
    FILE *fp=fopen(slot_file(selected_slot),"rb");
    if(!fp)return false;
    SaveData d={0};
    bool ok=fread(&d,sizeof(d),1,fp)==1;
    int extra=fgetc(fp);
    fclose(fp);
    if(!ok || extra!=EOF || d.magic!=0x47525333u || d.version!=1 ||
       d.chapter_stage<0 || d.chapter_stage>18 || d.mission<0 || d.mission>3 ||
       d.navi_hp<0 || d.navi_hp>3 || d.crystal_count<0 || d.crystal_count>3 ||
       !isfinite(d.px)||!isfinite(d.pz)||!isfinite(d.player_y)||!isfinite(d.vy)||
       !isfinite(d.vx)||!isfinite(d.vz)||!isfinite(d.yaw)||
       !isfinite(d.house_fall_progress)||!isfinite(d.child_x)||!isfinite(d.child_z) ||
       d.px < -9.5f || d.px > 9.5f || d.pz < -11.5f || d.pz > 6.5f ||
       d.player_y < 0.0f || d.player_y > 7.5f || d.house_fall_progress < 0.0f ||
       d.house_fall_progress > 1.01f)return false;
    chapter_stage=d.chapter_stage; dumpster_exit=(d.chapter_stage>=3); mission=d.mission; navi_hp=d.navi_hp;
    crystal_count=d.crystal_count;
    px=d.px; pz=d.pz; player_y=d.player_y; vy=d.vy; vx=d.vx; vz=d.vz; yaw=d.yaw;
    house_fall_progress=d.house_fall_progress; child_x=d.child_x; child_z=d.child_z;
    for(int i=0;i<3;i++)crystals[i]=d.crystals[i]!=0;
    cinematic=false; opening_stage=2; dialogue=false; gravity=false;
    camera_y=1.68f; camera_pitch=0.20f; cinematic_focal=205.0f;
    slot_exists[selected_slot]=true;
    save_exists=true;
    return true;
}
int main(void){
    gfxInitDefault(); gfxSet3D(false);
    /* Inicializa PICA200 sin cambiar aun el renderizador estable por software. */
    bool gpu_ready=C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    scan_slots();
    while(aptMainLoop()){
        hidScanInput(); u32 down=hidKeysDown(),held=hidKeysHeld();
        /* Reloj global de animacion: NPC, Dusty y efectos siguen vivos incluso sin mover a Kat. */
        if(!paused) anim_time+=0.060f;
        circlePosition pad; hidCircleRead(&pad);
        circlePosition cpad; hidCstickRead(&cpad);
        if(title_screen){
            if(down&KEY_UP)selected_slot=(selected_slot+2)%3;
            if(down&KEY_DOWN)selected_slot=(selected_slot+1)%3;
            if(down&KEY_A){
                if(slot_exists[selected_slot]){
                    if(load_game())title_screen=false;
                }else{
                    title_screen=false;cinematic=true;cinematic_frame=0;opening_stage=0;apple_y=5.8f;
                    px=0;pz=0;player_y=0;vy=0;vx=0;vz=0;yaw=0;gravity=false;
                    nevi_x=5.0f;nevi_z=-6.2f;touch_aim_active=false;
                    chapter_stage=0;dumpster_exit=false;mission=0;navi_hp=3;crystal_count=0;house_fall_progress=0;house_resist=0;
                    child_x=5.6f;child_z=-7.4f;for(int i=0;i<3;i++)crystals[i]=false;
                    dialogue=false;line=0;camera_y=2.05f;camera_pitch=0.22f;cinematic_focal=205.0f;
                }
            }
        }
        if(!title_screen && cinematic && (down&KEY_START)){
            /* START salta la escena actual; no cierra la aplicacion. */
            if(opening_stage==0){
                opening_stage=1; cinematic_frame=0;
                camera_y=1.85f; cinematic_focal=205.0f; yaw=0.0f;
            }else{
                cinematic=false; opening_stage=2; cinematic_frame=0;
                camera_y=2.4f; cinematic_focal=190.0f; yaw=0.0f;
                start_dialogue(0,5,1);
            }
        }
        if(!title_screen && cinematic){
            cinematic_frame++;
            if(opening_stage==1){
                /* Plano cinematografico: primerisimo plano del rostro de Kat y
                   zoom-out continuo que revela el basurero y a Dusty a su lado. */
                if(cinematic_frame<78){
                    float t=(float)cinematic_frame/78.0f;
                    camera_y=1.47f+0.025f*sinf((float)cinematic_frame*0.035f);
                    cinematic_focal=318.0f+5.0f*sinf(t*PI);
                    yaw=-0.018f+0.012f*t;
                }else if(cinematic_frame<245){
                    float t=(float)(cinematic_frame-78)/167.0f;
                    float ease=t*t*(3.0f-2.0f*t);
                    camera_y=1.49f+0.52f*ease;
                    cinematic_focal=318.0f-140.0f*ease;
                    yaw=-0.006f-0.035f*ease;
                }else{
                    float t=fminf(1.0f,(float)(cinematic_frame-245)/85.0f);
                    camera_y=2.01f+0.035f*sinf((float)cinematic_frame*0.022f);
                    cinematic_focal=178.0f+2.0f*t;
                    yaw=-0.041f+0.035f*t;
                }
                if(cinematic_frame>=330){
                    /* Entregar el control con Kat ya de pie y la fisica reiniciada.
                       Evita heredar una pose/velocidad residual de la escena de despertar. */
                    cinematic=false; opening_stage=2; chapter_stage=0;
                    px=0.0f; pz=0.0f; player_y=0.0f; vy=0.0f;
                    vx=0.0f; vz=0.0f; walk_vx=0.0f; walk_vz=0.0f; move_amount=0.0f;
                    camera_y=1.95f; camera_pitch=0.22f;
                    cinematic_focal=178.0f; yaw=0.0f;
                    start_dialogue(0,5,1);
                }
            } else if(cinematic_frame<100){
                float t=(float)cinematic_frame/100.0f;                cinematic_focal=166.0f+26.0f*t;
                camera_y=2.05f+sinf((float)cinematic_frame*0.014f)*0.10f;
                yaw=sinf((float)cinematic_frame*0.008f)*0.095f;
            } else if(cinematic_frame<310){
                float t=(float)(cinematic_frame-100)/210.0f;
                cinematic_focal=192.0f+48.0f*t;
                apple_y=5.8f-4.95f*(t*t*(3.0f-2.0f*t));
                camera_y=2.12f+(5.8f-apple_y)*0.12f;
                yaw=sinf((float)cinematic_frame*0.010f)*0.065f;
            } else if(cinematic_frame<385){
                float t=(float)(cinematic_frame-310)/75.0f;
                apple_y=0.85f+fabsf(sinf(t*PI))*0.22f*(1.0f-t);
                cinematic_focal=240.0f+10.0f*sinf(t*PI);
                camera_y=2.78f+sinf(t*PI)*0.06f;
                yaw=0.035f-sinf(t*PI)*0.035f;
            } else if(cinematic_frame<510){
                float t=(float)(cinematic_frame-385)/125.0f;
                cinematic_focal=250.0f-60.0f*(t*t*(3.0f-2.0f*t));
                camera_y=2.78f-0.42f*t;
                yaw=0.035f*(1.0f-t);
            } else {
                opening_stage=1; cinematic_frame=0;
                camera_y=1.85f; cinematic_focal=205.0f; yaw=0.0f;
            }
        }
        if(!title_screen && dialogue && !paused && !cinematic)dialogue_ticks+=2;
        if(!title_screen && !cinematic && (down&KEY_START)){paused=!paused;pause_page=0;pause_selection=0;}
        if(paused){
            if(pause_page==0){
                if(down&KEY_UP)pause_selection=(pause_selection+5)%6;
                if(down&KEY_DOWN)pause_selection=(pause_selection+1)%6;
                if(down&KEY_B){paused=false;save_notice=0;}
                if(down&KEY_A){
                    if(pause_selection==0){paused=false;save_notice=0;}
                    else if(pause_selection==1)pause_page=1;
                    else if(pause_selection==2)pause_page=2;
                    else if(pause_selection==3){pause_page=3;pause_selection=0;}
                    else if(pause_selection==4)pause_page=4;
                    else if(pause_selection==5){title_screen=true;paused=false;pause_page=0;dialogue=false;cinematic=false;gravity=false;}
                }
            }else if(pause_page==3){
                if(down&KEY_UP)pause_selection=(pause_selection+2)%3;
                if(down&KEY_DOWN)pause_selection=(pause_selection+1)%3;
                if(pause_selection==0){
                    if(down&KEY_L)camera_sensitivity--;
                    if(down&KEY_R)camera_sensitivity++;
                    if(camera_sensitivity<1)camera_sensitivity=1;
                    if(camera_sensitivity>4)camera_sensitivity=4;
                }else if(pause_selection==1 && (down&KEY_A)){
                    invert_camera=!invert_camera;
                }
                if(down&KEY_B){pause_page=0;pause_selection=3;}
            }else{
                if(down&KEY_B || down&KEY_A){pause_page=0;pause_selection=0;}
            }
        }

        if(!title_screen && !cinematic && !paused && chapter_stage>=8 && (down&KEY_X)){gravity=!gravity;gravity_flash=1.0f;}
        /* Esquiva corta: impulso lateral/frontal con enfriamiento para evitar spam. */
        if(dodge_cooldown>0.0f)dodge_cooldown-=0.06f;
        if(!title_screen && !cinematic && !paused && !dialogue && chapter_stage>=8 && (down&KEY_ZL) && dodge_cooldown<=0.0f){
            float dx=sinf(yaw), dz=cosf(yaw);
            if(held&KEY_LEFT){dx=-cosf(yaw);dz=sinf(yaw);}
            else if(held&KEY_RIGHT){dx=cosf(yaw);dz=-sinf(yaw);}
            vx+=dx*0.075f; vz+=dz*0.075f;
            dodge_cooldown=0.72f; attack_flash=0.22f;
        }
        /* ZR fija o libera el objetivo durante el primer combate. */
        if(!title_screen && !cinematic && !paused && chapter_stage==10 && (down&KEY_ZR) && navi_hp>0){
            nevi_locked=!nevi_locked;
            if(nevi_locked)yaw=atan2f(nevi_x-px,nevi_z-pz);
        }
        if(nevi_locked && chapter_stage==10 && navi_hp>0){
            float target_yaw=atan2f(nevi_x-px,nevi_z-pz);
            float turn=target_yaw-yaw;
            while(turn>PI)turn-=2.0f*PI; while(turn< -PI)turn+=2.0f*PI;
            yaw+=turn*0.12f;
        }else if(chapter_stage!=10 || navi_hp<=0){nevi_locked=false;}
        /* IA ligera del Nevi: persigue a Kat y cambia de lado para no quedarse quieto. */
        if(!title_screen && !cinematic && !paused && chapter_stage==10 && navi_hp>0){
            nevi_ai_phase+=0.060f;
            float ax=px-nevi_x, az=pz-nevi_z;
            float ad=sqrtf(fmaxf(0.01f,ax*ax+az*az));
            float move=ad>3.1f?0.010f:(ad<2.0f?-0.008f:0.0f);
            nevi_x+=(ax/ad)*move;
            nevi_z+=(az/ad)*move;
            float strafe=sinf(nevi_ai_phase*1.7f)*0.0045f;
            nevi_x+=(-az/ad)*strafe;
            nevi_z+=(ax/ad)*strafe;
        }
        if(chapter_stage<8){gravity=false;vx=0.0f;vz=0.0f;}
        if(!title_screen && !cinematic && !paused && down&KEY_B && player_y<=0.02f){vy=0.055f;landing_flash=0.0f;}
        if(!title_screen && !cinematic && !paused && down&KEY_Y){dialogue=!dialogue;}
        if(gravity_kick_cooldown>0.0f)gravity_kick_cooldown=fmaxf(0.0f,gravity_kick_cooldown-0.06f);
        if(nevi_hit_flash>0.0f)nevi_hit_flash=fmaxf(0.0f,nevi_hit_flash-0.055f);
        if(!title_screen && !cinematic && !paused && (down&KEY_A)){
            if(dialogue)advance_dialogue();
            else if(chapter_stage==10 && navi_hp>0){
                float dx=px-nevi_x,dz=pz-nevi_z,dist2=dx*dx+dz*dz;
                bool gravity_hit=gravity && gravity_energy>=15.0f && gravity_kick_cooldown<=0.0f && dist2<72.25f;
                bool close_hit=dist2<5.0f;
                if(gravity_hit || close_hit){
                    navi_hp--; attack_flash=0.42f; nevi_hit_flash=0.62f;
                    if(gravity_hit){
                        gravity_energy=fmaxf(0.0f,gravity_energy-15.0f);
                        gravity_kick_cooldown=0.58f;
                        float dist=sqrtf(fmaxf(0.01f,dist2));
                        nevi_x+=(nevi_x-px)/dist*0.62f;
                        nevi_z+=(nevi_z-pz)/dist*0.62f;
                    }
                    if(navi_hp<=0){nevi_locked=false;start_dialogue(15,15,12);}
                }
            }
        }
        if(!title_screen && !cinematic && !paused && (held&KEY_L) && !(held&(KEY_UP|KEY_DOWN)))yaw+=(invert_camera?1.0f:-1.0f)*(0.0070f*(float)camera_sensitivity);
        if(!title_screen && !cinematic && !paused && (held&KEY_R))yaw+=(invert_camera?-1.0f:1.0f)*(0.0070f*(float)camera_sensitivity);
        /* En 2DS original, L + cruceta arriba/abajo inclina la camara. */
        if(!title_screen && !cinematic && !paused && (held&KEY_L)){
            if(held&KEY_UP)camera_pitch+=0.006f*(float)camera_sensitivity;
            if(held&KEY_DOWN)camera_pitch-=0.006f*(float)camera_sensitivity;
            if(camera_pitch<0.14f)camera_pitch=0.14f;
            if(camera_pitch>0.42f)camera_pitch=0.42f;
        }
        /* C-stick: control independiente de la orientacion vertical de la camara.
           En modelos sin C-stick el control L/R sigue disponible. */
        if(!title_screen && !cinematic && !paused){
            float cx=(float)cpad.dx, cy=(float)cpad.dy;
            if(fabsf(cx)>24.0f)yaw+=(invert_camera?-1.0f:1.0f)*(cx/156.0f)*0.022f*(float)camera_sensitivity;
            if(fabsf(cy)>24.0f){camera_pitch-=(cy/156.0f)*0.007f*(float)camera_sensitivity;
                if(camera_pitch<0.14f)camera_pitch=0.14f;
                if(camera_pitch>0.42f)camera_pitch=0.42f;}
        }
        if(!title_screen && !cinematic && !paused && !dialogue){
            /* Movimiento robusto: Circle Pad con zona muerta y cruceta como respaldo. */
            float rawx=(float)pad.dx, rawy=(float)pad.dy;
            if(fabsf(rawx)<18.0f)rawx=0.0f;
            if(fabsf(rawy)<18.0f)rawy=0.0f;
            float mx=(rawx/156.0f)*0.085f;
            float mz=-(rawy/156.0f)*0.085f;
            if(held&KEY_LEFT)mx-=0.085f;
            if(held&KEY_RIGHT)mx+=0.085f;
            if(!(held&KEY_L) && (held&KEY_UP))mz+=0.085f;
            if(!(held&KEY_L) && (held&KEY_DOWN))mz-=0.085f;
            float move_len=sqrtf(mx*mx+mz*mz);
            if(move_len>0.085f){mx*=0.085f/move_len;mz*=0.085f/move_len;}
            /* Aceleracion y frenado progresivos: menos tirones al iniciar o soltar. */
            float response=(move_len>0.002f)?0.24f:0.17f;
            walk_vx+=(mx-walk_vx)*response;
            walk_vz+=(mz-walk_vz)*response;
            float smooth_len=sqrtf(walk_vx*walk_vx+walk_vz*walk_vz);
            move_amount=fminf(1.0f,smooth_len/0.085f);
            /* El ciclo de piernas avanza segun la distancia recorrida, no el reloj global. */
            gait_phase+=smooth_len*2.2f;
            if(gait_phase>=2.0f*PI)gait_phase-=2.0f*PI;
            px+=walk_vx*cosf(yaw)+walk_vz*sinf(yaw);
            pz+=walk_vz*cosf(yaw)-walk_vx*sinf(yaw);
            resolve_stage_collisions();
            if(px < -9.0f){px=-9.0f;walk_vx=0.0f;}
            if(px > 9.0f){px=9.0f;walk_vx=0.0f;}
            if(pz < -11.0f){pz=-11.0f;walk_vz=0.0f;}
            if(pz > 6.0f){pz=6.0f;walk_vz=0.0f;}
            /* Ascenso escalonado: diez niveles alineados con los peldaños visibles.
               Una pequena interpolacion en cada borde evita que Kat se atasque. */
            if(chapter_stage==2){
                float stair_pos=(-pz-4.48f)/0.405f;
                if(stair_pos<0.0f)stair_pos=0.0f;
                if(stair_pos>9.0f)stair_pos=9.0f;
                float stair_level=floorf(stair_pos);
                float stair_blend=stair_pos-stair_level;
                if(stair_blend>0.82f)stair_blend=1.0f;
                else if(stair_blend<0.18f)stair_blend=0.0f;
                else stair_blend=(stair_blend-0.18f)/0.64f;
                player_y=0.205f*(stair_level+stair_blend);
            }else if(chapter_stage<8){player_y=0.0f;}
            /* Los cristales son coleccionables, no obstaculos: se absorben al
               acercarse desde que Kat llega a la plaza, sin exigir una mision tardia. */
            if(chapter_stage>=3){
                for(int i=0;i<3;i++)if(!crystals[i]){
                    float cx=-3.0f+(float)i*3.0f;
                    float dx=px-cx, dz=pz+4.8f;
                    if(dx*dx+dz*dz<1.05f && fabsf(player_y-1.15f)<1.55f){
                        crystals[i]=true; crystal_count++;
                        crystal_pickup_x=cx; crystal_pickup_z=-4.8f; crystal_pickup_flash=1.0f;
                        gravity_energy=fminf(100.0f,gravity_energy+12.0f);
                        gravity_flash=fmaxf(gravity_flash,0.55f);
                    }
                }
            }
        }
        if(!title_screen && !cinematic && !paused && (down&KEY_TOUCH)){
            touchPosition t;hidTouchRead(&t);
            if(dialogue && t.px>=74 && t.px<=246 && t.py>=184 && t.py<=220){
                advance_dialogue();
            }
        }
        if(!title_screen && !cinematic && !paused && chapter_stage>=8 && held&KEY_TOUCH && !dialogue){
            touchPosition t;hidTouchRead(&t);
            /* La pantalla tactil apunta el impulso gravitatorio:
               izquierda/derecha orienta el rumbo; arriba/abajo inclina el impulso. */
            touch_aim_x=(int)t.px; touch_aim_y=(int)t.py; touch_aim_active=true;
            gravity_dir_yaw=((float)t.px/320.0f-0.5f)*PI;
            gravity_dir_pitch=(0.5f-(float)t.py/240.0f)*PI;
            if(gravity_dir_pitch>1.45f)gravity_dir_pitch=1.45f;
            if(gravity_dir_pitch< -1.45f)gravity_dir_pitch=-1.45f;
            gravity=true;
        }
        if(!(held&KEY_TOUCH))touch_aim_active=false;
        /* Nevi detecta a Kat y se acerca despacio cuando entra en su zona. */
        if(!title_screen && !cinematic && !paused && !dialogue && chapter_stage==10){
            float ndx=px-nevi_x, ndz=pz-nevi_z;
            float nd=sqrtf(ndx*ndx+ndz*ndz);
            if(nd>1.65f && nd<8.5f){
                float step=fminf(0.010f,nd-1.65f);
                nevi_x+=(ndx/nd)*step; nevi_z+=(ndz/nd)*step;
            }
        }
        /* La fisica gravitatoria solo existe tras el tutorial de Dusty.
           Antes de obtener poderes, Kat camina sin acumular velocidad vertical. */
        if(!title_screen && !cinematic && !paused && !dialogue && chapter_stage>=8){
            if(gravity){
                gravity_energy=fmaxf(0.0f,gravity_energy-0.10f);
                if(gravity_energy<=0.0f){gravity=false;}
                float cp=cosf(gravity_dir_pitch);
                vx+=sinf(gravity_dir_yaw)*cp*0.0014f;
                vy+=sinf(gravity_dir_pitch)*0.0014f;
                vz+=cosf(gravity_dir_yaw)*cp*0.0014f;
                if(vx>0.035f)vx=0.035f;if(vx< -0.035f)vx=-0.035f;
                if(vy>0.035f)vy=0.035f;if(vy< -0.035f)vy=-0.035f;
                if(vz>0.035f)vz=0.035f;if(vz< -0.035f)vz=-0.035f;
            }else{
                gravity_energy=fminf(100.0f,gravity_energy+0.052f);
                vy-=0.0024f;if(vy< -0.045f)vy=-0.045f;
                vx*=0.94f;vz*=0.94f;
            }
        }else if(chapter_stage<8 && (player_y>0.0f || vy>0.0f)){
            /* El salto normal funciona antes de desbloquear la gravedad. */
            vy-=0.0024f;
            if(vy< -0.045f)vy=-0.045f;
            vx=0.0f; vz=0.0f;
        }else if(!gravity){
            /* En reposo, detener el impulso sin anular un salto en curso. */
            if(player_y<=0.0f)vy=0.0f;
            vx*=0.70f; vz*=0.70f;
        }
        if(!cinematic && !paused){
            if(attack_flash>0.0f)attack_flash-=0.06f;
            if(chapter_stage==1 && !dialogue && pz<-3.75f){
                start_dialogue(26,28,2);
            }
            if(chapter_stage==2 && !dumpster_exit && !dialogue && pz<-8.25f){
                /* Solo aqui, al completar fisicamente las escaleras, cambia el escenario. */
                dumpster_exit=true; chapter_stage=3; px=0.0f; pz=0.0f; player_y=0.0f; vy=0.0f;
                walk_vx=0.0f; walk_vz=0.0f; move_amount=0.0f;
                camera_y=1.68f; camera_pitch=0.20f; yaw=0.0f;
                start_dialogue(9,9,4);
            }
            if(chapter_stage==3 && !dialogue)start_dialogue(9,9,4);
            if(chapter_stage==4 && move_amount>0.15f)start_dialogue(10,10,6);
            if(chapter_stage==6 && !dialogue && (down&KEY_B))start_dialogue(11,11,8);
            if(chapter_stage==8 && gravity && player_y>0.7f)start_dialogue(12,14,10);
            if(chapter_stage==12 && !dialogue){float dx=px-child_x,dz=pz-child_z;if(dx*dx+dz*dz<2.2f)start_dialogue(16,16,13);}
            if(chapter_stage==16 && !dialogue)start_dialogue(21,22,17);
            if(chapter_stage==17 && !dialogue){float dx=px-7.2f,dz=pz+8.8f;if(dx*dx+dz*dz<2.0f)start_dialogue(23,25,18);}
            if(chapter_stage>=13 && chapter_stage<16){
                /* La casa se desliza y cae mientras Kat intenta ponerla a salvo. */
                if(chapter_stage==15 && house_fall_progress<1.0f){
                    /* Kat puede frenar la caída acercándose y apuntando la gravedad hacia arriba. */
                    float hx=px-4.15f, hz=pz+2.72f;
                    bool helping=(hx*hx+hz*hz<11.5f && gravity && gravity_dir_pitch>0.25f);
                    house_resist=helping?1.0f:0.0f;
                    house_fall_progress+=helping?0.00042f:0.0016f;
                    if(house_fall_progress>=1.0f){
                        house_fall_progress=1.0f;
                        start_dialogue(19,20,16);
                    }
                }
                /* El hijo sigue a Kat a una distancia corta durante el regreso. */
                float tx=px-sinf(yaw)*0.95f, tz=pz+cosf(yaw)*0.95f;
                float fx=tx-child_x, fz=tz-child_z;
                float fd=sqrtf(fx*fx+fz*fz);
                if(fd>0.42f){float step=fminf(0.045f,fd-0.42f);child_x+=fx/fd*step;child_z+=fz/fd*step;}
                float ex=px-2.7f, ez=pz+1.8f;
                if(chapter_stage==13 && ex*ex+ez*ez<3.2f){
                    chapter_stage=14;
                    start_dialogue(17,18,15);
                }
            }
        }
        /* La mision de rescate reemplaza temporalmente los objetivos de prueba. */
        if(!title_screen && !cinematic && !paused && !dialogue){
            float previous_height=player_y;
            player_y+=vy;
            px+=vx;pz+=vz;
            resolve_stage_collisions();
            if(player_y<0){player_y=0;vy=0;if(previous_height>0.08f)landing_flash=1.0f;}
            if(player_y>7.0f){player_y=7.0f;vy=0;}
            if(chapter_stage<=2){
                /* Dentro del basurero Kat no puede salir por los laterales ni atravesar los muros. */
                if(px < -8.05f){px=-8.05f;vx=0;walk_vx=0;}
                if(px > 8.05f){px=8.05f;vx=0;walk_vx=0;}
                if(pz < -9.35f){pz=-9.35f;vz=0;walk_vz=0;}
                if(pz > 6.0f){pz=6.0f;vz=0;walk_vz=0;}
            }else{
                if(px < -9.0f){px=-9.0f;vx=0;} if(px > 9.0f){px=9.0f;vx=0;}
                if(pz < -11.0f){pz=-11.0f;vz=0;} if(pz > 6.0f){pz=6.0f;vz=0;}
            }
            /* La camara acompana la altura de Kat sin saltos bruscos. */
            /* Seguimiento vertical estable: centra a Kat sin que la camara
               caiga hacia el suelo cuando vuelve a altura cero. */
            float camera_target=1.68f+player_y*0.36f+vy*2.0f;
            camera_y+=(camera_target-camera_y)*0.075f;
            if(camera_y<1.55f)camera_y=1.55f;
            if(camera_y>4.6f)camera_y=4.6f;
            if(chapter_stage>=13){
                if(mission==0 && (fabsf(px)>2.2f || fabsf(pz)>2.2f))mission=1;
                if(mission==1 && gravity && player_y>1.5f)mission=2;
                if(mission==2 && pz < -7.2f)mission=3;
            }
        }
        if(landing_flash>0.0f)landing_flash=fmaxf(0.0f,landing_flash-0.035f);
        if(crystal_pickup_flash>0.0f)crystal_pickup_flash=fmaxf(0.0f,crystal_pickup_flash-0.045f);
        /* Dusty sigue a Kat a distancia corta una vez comienza la exploracion. */
        if(!title_screen && !cinematic && !paused && opening_stage==2 && chapter_stage>=3){
            float tx=px-sinf(yaw)*1.15f, tz=pz+cosf(yaw)*1.15f;
            float fx=tx-dusty_x, fz=tz-dusty_z;
            float fd=sqrtf(fx*fx+fz*fz);
            if(fd>0.72f){float step=fminf(0.065f,(fd-0.72f)*0.10f);dusty_x+=fx/fd*step;dusty_z+=fz/fd*step;}
        }
        if(gravity_flash>0.0f)gravity_flash=fmaxf(0.0f,gravity_flash-0.045f);
        /* Calcular seno/coseno de camara una vez por frame, no por vertice. */
        yaw_sin=sinf(yaw); yaw_cos=cosf(yaw);
        /* Render mono estable: el rasterizador por software no debe dibujar
           una segunda vista estereoscopica en cada frame. */
        gfxSet3D(false);
        draw_eye(GFX_LEFT,0.0f);
        draw_map();
        {u16 bw=0,bh=0;uint8_t *bf=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&bw,&bh);
         if(bf){bw=320;bh=240;
             /* Cabecera del mapa: estilo de interfaz de aventura. */
             map_rect(bf,bw,bh,0,0,bw,22,rgb(24,23,34));
             map_rect(bf,bw,bh,0,21,bw,2,rgb(218,192,153));
             draw_text_any(bf,bw,bh,12,7,"HEKSEVILLE",rgb(255,239,205),1,110);
             draw_text_any(bf,bw,bh,205,7,"MAPA",rgb(188,211,215),1,70);
             /* Objetivo y leyenda de controles, siempre visibles. */
             draw_text_any(bf,bw,bh,10,26,"OBJ:",rgb(255,225,183),1,28);
             const char *map_goal="EXPLORA LA PLAZA";
             if(chapter_stage==0)map_goal="EXPLORA EL BASURERO";
             else if(chapter_stage==1)map_goal="SIGUE A DUSTY";
             else if(chapter_stage==2)map_goal="SUBE LAS ESCALERAS";
             else if(chapter_stage<=5)map_goal="ENCUENTRA A AUJEAN";
             else if(chapter_stage<=8)map_goal="APRENDE LA GRAVEDAD";
             else if(chapter_stage<=11)map_goal="DETEN A LOS NEVI";
             else if(chapter_stage<=12)map_goal="RESCATA A EUGIE";
             else if(chapter_stage<=15)map_goal="VUELVE CON AUJEAN";
             else if(chapter_stage<=17)map_goal="BUSCA LA PUERTA";
             else map_goal="CAPITULO COMPLETADO";
             draw_text_any(bf,bw,bh,43,26,map_goal,rgb(255,245,224),1,260);
             map_rect(bf,bw,bh,8,220,304,16,rgb(24,23,34));
             const char *map_controls=chapter_stage<4?"PAD / CRUCETA: MOVER":
                                      chapter_stage<8?"PAD MOVER   B SALTAR":
                                      "PAD MOVER  B SALTAR  X GRAVEDAD";
             draw_text_any(bf,bw,bh,12,225,map_controls,rgb(220,205,180),1,205);
             draw_text_any(bf,bw,bh,226,225,dialogue?"A / TOCAR":"A ACCION",rgb(255,225,183),1,72);
             if(dialogue){
                 map_rect(bf,bw,bh,74,184,172,36,rgb(40,31,48));
                 map_rect(bf,bw,bh,76,186,168,32,rgb(179,126,87));
                 draw_text_any(bf,bw,bh,111,197,"SIGUIENTE",rgb(255,247,225),2,150);
             }else{
                 draw_text_any(bf,bw,bh,188,207,"TOCA PARA",rgb(220,205,180),1,65);
                 draw_text_any(bf,bw,bh,188,216,"DIRIGIR",rgb(220,205,180),1,65);
             }
             if(chapter_stage>=8 && !dialogue){
                 if(chapter_stage==10 && navi_hp>0){
                     draw_text_any(bf,bw,bh,12,165,nevi_locked?"OBJETIVO FIJADO":"ZR: FIJAR OBJETIVO",rgb(245,188,220),1,150);
                     draw_text_any(bf,bw,bh,12,176,"ZL: ESQUIVAR",rgb(225,205,224),1,120);
                     draw_text_any(bf,bw,bh,174,165,"VIDA NEVI",rgb(255,218,235),1,65);
                     map_rect(bf,bw,bh,174,177,126,9,rgb(57,39,55));
                     map_rect(bf,bw,bh,175,178,navi_hp*41,7,rgb(226,104,170));
                     draw_text_any(bf,bw,bh,174,190,gravity?"A: GOLPE GRAVITATORIO":"A: ATAQUE CERCANO",rgb(246,196,220),1,142);
                 }
                 /* Barra de energia gravitatoria en la pantalla tactil. */
                 map_rect(bf,bw,bh,12,190,142,9,rgb(55,43,59));
                 map_rect(bf,bw,bh,13,191,(int)(gravity_energy*1.40f),7,rgb(224,126,185));
                 draw_text_any(bf,bw,bh,12,179,"ENERGIA",rgb(246,196,220),1,70);
                 map_disc(bf,bw,bh,270,170,28,rgb(80,49,82));
                 map_disc(bf,bw,bh,270,170,23,rgb(24,25,39));
                 map_disc(bf,bw,bh,270,170,15,rgb(91,54,98));
                 map_rect(bf,bw,bh,267,145,6,50,rgb(124,91,130));
                 map_rect(bf,bw,bh,245,167,50,6,rgb(124,91,130));
                 if(touch_aim_active){
                     map_disc(bf,bw,bh,touch_aim_x,touch_aim_y,10,rgb(246,169,204));
                     map_disc(bf,bw,bh,touch_aim_x,touch_aim_y,6,rgb(40,30,51));
                     map_rect(bf,bw,bh,touch_aim_x-1,touch_aim_y-13,2,26,rgb(255,218,236));
                     map_rect(bf,bw,bh,touch_aim_x-13,touch_aim_y-1,26,2,rgb(255,218,236));
                 }
                 draw_text_any(bf,bw,bh,188,185,"APUNTA GRAVEDAD",rgb(246,196,220),1,125);
             }
         }}
        if(paused){
            u16 tw=0,th=0; uint8_t *tf=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&tw,&th);
            if(tf){tw=400;th=240;
                map_rect(tf,tw,th,0,0,tw,th,rgb(24,23,34));
                map_rect(tf,tw,th,0,0,tw,24,rgb(43,35,53));
                map_rect(tf,tw,th,0,23,tw,2,rgb(218,192,153));
                draw_text_any(tf,tw,th,16,7,"GRAVITY RUSH",rgb(255,239,205),2,180);
                if(pause_page==0){
                    const char *items[6]={"CONTINUAR","MISIONES","MAPA","AJUSTES","CONTROLES","VOLVER AL TITULO"};
                    draw_text_any(tf,tw,th,24,42,"MENU DE PAUSA",rgb(230,164,111),2,190);
                    for(int i=0;i<6;i++){
                        int yy=72+i*25;
                        if(i==pause_selection)map_rect(tf,tw,th,18,yy-4,220,21,rgb(82,61,72));
                        draw_text_any(tf,tw,th,30,yy,items[i],i==pause_selection?rgb(255,247,225):rgb(208,195,184),1,200);
                    }
                    draw_text_any(tf,tw,th,258,78,"A: ELEGIR",rgb(255,239,205),1,125);
                    draw_text_any(tf,tw,th,258,101,"B: VOLVER",rgb(220,205,180),1,125);
                    draw_text_any(tf,tw,th,258,140,"GUARDADO",rgb(230,164,111),1,120);
                    draw_text_any(tf,tw,th,258,157,"AL FINAL",rgb(230,164,111),1,120);
                    draw_text_any(tf,tw,th,258,185,save_exists?"HAY PARTIDA":"SIN PARTIDA",rgb(208,195,184),1,130);
                }else if(pause_page==1){
                    draw_text_any(tf,tw,th,24,48,"MISIONES",rgb(230,164,111),2,180);
                    const char *goal=chapter_stage<=2?"Explora la plaza":chapter_stage<=5?"Encuentra a Aujean":chapter_stage<=8?"Aprende a usar la gravedad":chapter_stage<=11?"Deten a los Nevi":chapter_stage<=13?"Rescata a Eugie":chapter_stage<=15?"Regresa con Aujean":chapter_stage<=17?"Busca la puerta misteriosa":"Capitulo 1 completado";
                    draw_text_any(tf,tw,th,28,94,"OBJETIVO ACTUAL:",rgb(255,239,205),1,220);
                    draw_text_any(tf,tw,th,28,119,goal,rgb(220,205,180),1,320);
                    draw_text_any(tf,tw,th,28,165,"CRISTALES:",rgb(255,239,205),1,120);
                    draw_text_any(tf,tw,th,145,165,crystal_count==3?"3 / 3":crystal_count==2?"2 / 3":crystal_count==1?"1 / 3":"0 / 3",rgb(220,205,180),1,90);
                    draw_text_any(tf,tw,th,28,207,"A o B: VOLVER",rgb(188,211,215),1,160);
                }else if(pause_page==2){
                    draw_text_any(tf,tw,th,24,48,"MAPA DE HEKSEVILLE",rgb(230,164,111),2,240);
                    draw_text_any(tf,tw,th,28,94,"PANTALLA INFERIOR",rgb(255,239,205),1,220);
                    draw_text_any(tf,tw,th,28,120,"Muestra tu posicion y el objetivo.",rgb(220,205,180),1,330);
                    draw_text_any(tf,tw,th,28,207,"A o B: VOLVER",rgb(188,211,215),1,160);
                }else if(pause_page==3){
                    draw_text_any(tf,tw,th,24,48,"AJUSTES",rgb(230,164,111),2,180);
                    const char *sens=camera_sensitivity==1?"BAJA":camera_sensitivity==2?"NORMAL":camera_sensitivity==3?"ALTA":"MAXIMA";
                    if(pause_selection==0)map_rect(tf,tw,th,20,82,350,45,rgb(65,51,65));
                    draw_text_any(tf,tw,th,28,91,"SENSIBILIDAD CAMARA",rgb(255,239,205),1,250);
                    draw_text_any(tf,tw,th,28,114,sens,rgb(220,205,180),1,150);
                    if(pause_selection==1)map_rect(tf,tw,th,20,138,350,22,rgb(65,51,65));
                    draw_text_any(tf,tw,th,28,147,"INVERTIR CAMARA",rgb(255,239,205),1,220);
                    draw_text_any(tf,tw,th,250,147,invert_camera?"SI":"NO",rgb(220,205,180),1,50);
                    draw_text_any(tf,tw,th,28,178,"AUDIO: PROXIMAMENTE",rgb(188,211,215),1,220);
                    draw_text_any(tf,tw,th,28,207,"ARRIBA/ABAJO: ELEGIR  L/R: CAMBIAR",rgb(188,211,215),1,330);
                }else{
                    draw_text_any(tf,tw,th,24,48,"CONTROLES",rgb(230,164,111),2,180);
                    draw_text_any(tf,tw,th,28,83,"CIRCLE PAD / CRUCETA: MOVER",rgb(255,239,205),1,330);
                    draw_text_any(tf,tw,th,28,108,"B: SALTAR",rgb(220,205,180),1,200);
                    draw_text_any(tf,tw,th,28,133,"X + PANTALLA TACTIL: GRAVEDAD",rgb(220,205,180),1,340);
                    draw_text_any(tf,tw,th,28,158,"L / R: GIRAR  L+ARR/ABA: INCLINAR",rgb(220,205,180),1,250);
                    draw_text_any(tf,tw,th,28,183,"A: ACCION / DIALOGO",rgb(220,205,180),1,250);
                    draw_text_any(tf,tw,th,28,207,"A o B: VOLVER",rgb(188,211,215),1,160);
                }
            }
            u16 bw2=0,bh2=0;uint8_t *bf2=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&bw2,&bh2);
            if(bf2){bw2=320;bh2=240;}
            if(bf2 && pause_page!=2){
                map_rect(bf2,bw2,bh2,0,0,bw2,bh2,rgb(24,23,34));
                map_rect(bf2,bw2,bh2,0,0,bw2,22,rgb(43,35,53));
                draw_text_any(bf2,bw2,bh2,12,7,"PAUSA",rgb(255,239,205),1,90);
                draw_text_any(bf2,bw2,bh2,18,58,pause_page==0?"USA ARRIBA Y ABAJO":pause_page==3?"AJUSTES DE CAMARA":"INFORMACION",rgb(230,164,111),1,230);
                draw_text_any(bf2,bw2,bh2,18,91,"A: SELECCIONAR",rgb(220,205,180),1,180);
                draw_text_any(bf2,bw2,bh2,18,117,"B: VOLVER",rgb(220,205,180),1,150);
                draw_text_any(bf2,bw2,bh2,18,174,"PROGRESO DEL CAPITULO",rgb(255,239,205),1,230);
                draw_text_any(bf2,bw2,bh2,18,198,save_exists?"GUARDADO DISPONIBLE":"SE GUARDA AL COMPLETAR",rgb(188,211,215),1,260);
            }else if(bf2){
                map_rect(bf2,bw2,bh2,0,0,bw2,22,rgb(43,35,53));
                draw_text_any(bf2,bw2,bh2,12,7,"MAPA - B PARA VOLVER",rgb(255,239,205),1,240);
            }
        }
        if(title_screen){
            u16 tw=0,th=0;uint8_t *tf=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&tw,&th);
            if(tf){tw=400;th=240;
                /* Portada nocturna animada: cielo por bandas, estrellas y resplandor gravitatorio. */
                for(int y=0;y<240;y+=12){
                    float t=(float)y/240.0f;
                    Color sky=rgb((int)(18+18*t),(int)(21+9*t),(int)(43+15*t));
                    map_rect(tf,tw,th,0,y,tw,12,sky);
                }
                for(int i=0;i<34;i++){
                    int sx=(i*73+19)%(int)tw, sy=(i*41+13)%166;
                    int twinkle=(int)(3.0f+2.0f*sinf(anim_time*1.8f+i));
                    map_disc(tf,tw,th,sx,sy,twinkle>3?2:1,rgb(206,198,190));
                }
                /* Halo rosa y tres fragmentos que orbitan lentamente. */
                int hx=200,hy=126;
                map_disc(tf,tw,th,hx,hy,43,rgb(53,38,66));
                map_disc(tf,tw,th,hx,hy,35,rgb(25,27,48));
                for(int i=0;i<3;i++){
                    float a=anim_time*0.75f+(float)i*2.0943951f;
                    int gx=hx+(int)(54.0f*cosf(a));
                    int gy=hy+(int)(25.0f*sinf(a));
                    map_disc(tf,tw,th,gx,gy,6,rgb(111,54,104));
                    map_disc(tf,tw,th,gx,gy,3,rgb(235,116,184));
                }
                /* Silueta escalonada de Hekseville al fondo. */
                map_rect(tf,tw,th,0,169,tw,71,rgb(29,29,49));
                for(int x=0;x<400;x+=20){
                    int bh=22+(x*17%43);
                    map_rect(tf,tw,th,x,169-bh,16,bh,rgb(25,27,45));
                    for(int wy=0;wy<bh-8;wy+=13)
                        map_rect(tf,tw,th,x+5,169-bh+6+wy,3,4,rgb(168,128,105));
                }
                map_rect(tf,tw,th,0,169,tw,2,rgb(116,83,112));
                draw_text_any(tf,tw,th,47,28,"GRAVITY",rgb(255,232,205),3,306);
                draw_text_any(tf,tw,th,111,66,"RUSH",rgb(246,169,204),3,180);
                draw_text_any(tf,tw,th,143,103,"3DS",rgb(238,196,148),1,100);
                draw_text_any(tf,tw,th,89,218,"UNA AVENTURA DE GRAVEDAD",rgb(218,205,195),1,240);
                map_rect(tf,tw,th,54,18,292,1,rgb(218,192,153));
                map_rect(tf,tw,th,54,233,292,1,rgb(218,192,153));
            }
            u16 bw=0,bh=0;uint8_t *bf=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&bw,&bh);
            if(bf){bw=320;bh=240;
                map_rect(bf,bw,bh,0,0,bw,bh,rgb(19,21,35));
                map_rect(bf,bw,bh,0,0,bw,25,rgb(43,35,53));
                map_rect(bf,bw,bh,0,24,bw,2,rgb(218,192,153));
                draw_text_any(bf,bw,bh,12,8,"GRAVITY RUSH",rgb(255,239,205),1,170);
                draw_text_any(bf,bw,bh,222,8,"PARTIDA",rgb(188,211,215),1,85);
                for(int i=0;i<3;i++){
                    int yy=39+i*57;
                    int cardh=49;
                    bool active=i==selected_slot;
                    if(active){
                        map_rect(bf,bw,bh,7,yy-2,bw-14,cardh+4,rgb(130,78,111));
                        map_rect(bf,bw,bh,10,yy,bw-20,cardh,rgb(49,39,57));
                        map_rect(bf,bw,bh,10,yy,3,cardh,rgb(245,165,205));
                    }else{
                        map_rect(bf,bw,bh,10,yy,bw-20,cardh,rgb(30,32,48));
                        map_rect(bf,bw,bh,10,yy,bw-20,1,rgb(83,76,87));
                    }
                    char slotlabel[24];
                    snprintf(slotlabel,sizeof(slotlabel),"ESPACIO %d",i+1);
                    draw_text_any(bf,bw,bh,21,yy+8,slotlabel,
                                  active?rgb(255,224,225):rgb(205,195,190),1,115);
                    draw_text_any(bf,bw,bh,21,yy+27,
                                  slot_exists[i]?"PARTIDA GUARDADA":"NUEVA PARTIDA",
                                  slot_exists[i]?rgb(177,218,207):rgb(184,178,174),1,165);
                    draw_text_any(bf,bw,bh,226,yy+18,
                                  slot_exists[i]?"CONTINUAR":"INICIAR",
                                  active?rgb(255,210,229):rgb(230,205,174),1,82);
                    if(active){
                        int pulse=(int)(2.0f+2.0f*sinf(anim_time*3.0f));
                        map_disc(bf,bw,bh,300,yy+24,pulse,rgb(246,169,204));
                    }
                }
                map_rect(bf,bw,bh,8,215,bw-16,1,rgb(91,77,91));
                draw_text_any(bf,bw,bh,14,222,"ARRIBA/ABAJO: ELEGIR   A: ABRIR",
                              rgb(206,194,184),1,292);
            }
        }
        if(save_notice>0)save_notice--; else if(save_notice<0)save_notice++;
        gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();
    }
    if(gpu_ready)C3D_Fini();
    gfxExit();return 0;
}