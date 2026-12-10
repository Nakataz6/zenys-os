/* Потребител: име и парола (/zenys.cfg) */
#pragma once
struct user_cfg { char name[64]; unsigned char salt[16], hash[32]; int has_pw; };
extern struct user_cfg user;
void user_load(void);
int  user_save(void);
int  user_check(const char *pw);          /* 1 = вярна (или няма парола) */
int  user_set_password(const char *pw);   /* празна = без парола */
int  user_set_name(const char *name);
