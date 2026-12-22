/* Lagrange weights in 1/4096. The sum is exactly 4096. */
J18_FN static void J18_W(volatile const j18_zoom *z,u32 f,int *w)
{
    int sum=0;
    u32 n=z->n;
    for(u32 i=0;i<n;i++){
        int v=4096;
        for(u32 j=0;j<n;j++)if(j!=i){
            int a=(int)f-(int)z->focal[j],b=(int)z->focal[i]-(int)z->focal[j];
            u32 s=(v<0)^(a<0)^(b<0);
            u32 p=(u32)(v<0?-v:v)*(u32)(a<0?-a:a),d=(u32)(b<0?-b:b);
            v=(int)J18_DIV(p+d/2u,d);
            if(s)v=-v;
        }
        w[i]=v;sum+=v;
    }
    w[0]+=4096-sum;
}
