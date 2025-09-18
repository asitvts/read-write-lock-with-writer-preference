/*Multiple reader threads that can read shared data concurrently.

Multiple writer threads that must write exclusively (i.e., only one writer at a time, and no readers while writing).

But 

Writer-Preference Readers-Writers Problem

Writers shouldn't starve.
Readers must wait if a writer is waiting , even if readers have been waiting from before*/






#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
//#include <>


#define yes 1
#define no 0
#define read_limit 10000


typedef struct rwlock{
	
	// count of readers that are in critical section or waiting outside it, same for writer
	
	int readers_inside_count;
	int writer_inside;
	int readers_wait_count;
	int writers_wait_count;
	
	pthread_t writer_inside_id;		// id of the writer inside critical section
	
	pthread_t readers_inside_ids[read_limit];	// ids of all readers inside critical section
		
	
	pthread_mutex_t mutex;		// state mutex
	pthread_cond_t condR;		// state cond var for readers
	pthread_cond_t condW; 		// state cond var for writers


}rwlock;


void init(rwlock* lock){

	lock->readers_inside_count = 0;
	lock->writer_inside = no;
	lock->readers_wait_count = 0;
	lock->writers_wait_count = 0;
	
	lock->writer_inside_id=(pthread_t)(-1); 		// placeholder value denoting there is not writer currently inside the critical section 
	
	
	for(int i=0; i<read_limit; i++){			// same for all readers
		lock->readers_inside_ids[i]=(pthread_t)(-1);
	}
	
	pthread_mutex_init(&lock->mutex, NULL);
	pthread_cond_init(&lock->condR, NULL);
	pthread_cond_init(&lock->condW, NULL);

}


void readlock(rwlock* lock){

	pthread_mutex_lock(&lock->mutex);
	
	// wait conditions for a reader
	// there is a writer inside (likely) || max amount of readers are inside(unlikely) || more writers are waiting (likely)
	
	while(lock->readers_inside_count==read_limit || lock->writer_inside==yes || lock->writers_wait_count>0){		
	
		printf("reader waiting..\n");
		lock->readers_wait_count++;						// one more reader waiting now
		pthread_cond_wait(&lock->condR, &lock->mutex);		// give up the mutex
		lock->readers_wait_count--;						// no need to wait anymore, but check the condition again
	}	
	
	// lock acquired
	
	lock->readers_inside_count++;		// +1 inside
	
	for(int i=0; i<read_limit; i++){
		if(lock->readers_inside_ids[i]==(pthread_t)-1){
			lock->readers_inside_ids[i]=pthread_self();
			break;
		}
	}
	
	pthread_mutex_unlock(&lock->mutex);
	
	// comfortably reading now 
	
}



void writelock(rwlock* lock){

	pthread_mutex_lock(&lock->mutex);
	
	
	// in what cases will the writer wait
	// 1 when there is already a writer inside
	// 2 when there are readers inside
	
	while(lock->writer_inside==yes || lock->readers_inside_count>0){
	
		printf("writer waiting..\n");
		lock->writers_wait_count++;
		pthread_cond_wait(&lock->condW, &lock->mutex);
		lock->writers_wait_count--;	// one less waiting writer, but check condition again
	}
	
	// now the writer can enter		
	lock->writer_inside=yes;
	
	lock->writer_inside_id=pthread_self();
	
	
	pthread_mutex_unlock(&lock->mutex);
	
	// writer is now comfortably inside the ciritical section now

}


int unlock(rwlock* lock){

	pthread_mutex_lock(&lock->mutex);
	
	// Case 1: is a writer inside
	
	if(lock->writer_inside==yes){
	
		// is our thread the writer?
		
		if(lock->writer_inside_id == pthread_self()){
		
			// thus, our thread is the writer that is trying to exit
			
			lock->writer_inside=no;
			lock->writer_inside_id=(pthread_t)(-1);
			
			// now our writer has exited so it will signal
			
			// but if there are more writers waiting, it will only signal them
			
			if(lock->writers_wait_count>0){
				pthread_cond_signal(&lock->condW);
			}
			else if(lock->readers_wait_count>0){
				pthread_cond_broadcast(&lock->condR);		// for readers it is very crucial to use broadcast
			}
			else { /* no need to signal*/ }
			
			pthread_mutex_unlock(&lock->mutex);			// signalled now unlock
			return 0;
			
		}
		
		else{
			// we won't fall under this, under good conditions as, no reader can call "unlock" when there is a writer inside
			// because no reader will get a lock when there is a writer inside
			pthread_mutex_unlock(&lock->mutex);
			return -1;
		
		}
	}
	
	// now the case 2: reader inside has called for unlock
	
	lock->readers_inside_count--;		// reader exiting
	
	// remove its id from the array of ids
	for(int i=0; i<read_limit; i++){
		if(lock->readers_inside_ids[i]==pthread_self()){
			lock->readers_inside_ids[i]=(pthread_t)(-1);
			break;
		}
	}
	
	// now we signal (writer will be preferred)
	
	if(lock->writers_wait_count>0){
		pthread_cond_signal(&lock->condW);
	}
	else if(lock->readers_wait_count>0){
		pthread_cond_broadcast(&lock->condR);		// for readers it is very crucial to use broadcast
	}
	else { /* no need to signal*/ }
	
	pthread_mutex_unlock(&lock->mutex);
	
	
	return 0;	

}



void destroy(rwlock* lock){
	
	pthread_mutex_destroy(&lock->mutex);
	pthread_cond_destroy(&lock->condR);
	pthread_cond_destroy(&lock->condW);
	
}






int glob=0;



void* readfunc(void* arg){

	rwlock* lock = (rwlock*)arg;
	
	readlock(lock);

	
	printf("global variable read: %d\n", glob);
	usleep(10000);
	
	
	unlock(lock);
	
	return NULL;
}	

void* writefunc(void* arg){

	rwlock* lock = (rwlock*)arg;
	
	
	writelock(lock);

	
	printf("writing..\n");
	glob= (glob*2+568)%57378;		// some kind of random work
	usleep(10000);
	
	
	unlock(lock);
	
	
	return NULL;
}



int main(){

	rwlock* lock;
	lock = (rwlock*)calloc(1, sizeof(rwlock));
	
	init(lock);		// initialize lock

	pthread_t readers[400];
	pthread_t writers[400];
	
	
	int offset=0;
	for(int i=0; i<800; i++){
		if(i>=400)offset=400;
		
		pthread_create(&readers[i-offset], NULL, &readfunc, (void*)lock);
		pthread_create(&writers[i-offset], NULL, &writefunc, (void*)lock);
	}
	
	for(int i=0; i<400; i++){
		pthread_join(readers[i], NULL);
		
		
		pthread_join(writers[i], NULL);
	}
	
	destroy(lock);
	
	free(lock);
	lock=NULL;
	

	return 0;
}







