#include<stdio.h>
#include<stdlib.h>
#include<unistd.h>
#include<pthread.h>
#include<time.h>
#include<semaphore.h>
#include<sys/select.h>
#include<termios.h>

#define QUEUE_SIZE 100

struct queue {
	int writePos;
	int readPos;
	int *values;
	sem_t lock;
};

struct mySwitch {
	int portCount;
	struct queue **mQueue;
};

int lastMessage = -1;
int lastPort = -1;

/* Creates a queue initializing the read and write cursor, allocating memory for 
the messages and creates a semaphore for the readers and consumers synchronization */
struct queue* createQueue() {
	struct queue *q = malloc(sizeof(*q));
	if(q == NULL) {
		printf("Errore nell'allocazione del puntatore alla coda\n");
		exit(1);
	}
	q->readPos = 0;
	q->writePos = 0;
	q->values = calloc(QUEUE_SIZE, sizeof(int));

	if(sem_init(&(q->lock), 0, 1) != 0) {
		printf("Error while trying to initialize the synchronization semaphore. Exiting...");
		exit(1);
	}

	return q;
}

/* Creates a switch with as many ports as the argumento 'portCount' */
struct mySwitch* createSwitch(int portCount) {
	struct mySwitch *s = malloc(sizeof(*s));
	if(s == NULL) {
		printf("Errore nell'allocazione del puntatore allo switch\n");
		exit(1);
	}
	s->portCount = portCount;
	s->mQueue = malloc(sizeof(struct queue*)*portCount);
	if(s->mQueue == NULL) {
		printf("Errore nell'allocazione del puntatore alle code dello switch\n");
		exit(1);
	}

	for(int i = 0; i < portCount; i++) {
		s->mQueue[i] = createQueue();
	}

	return s;
}

/* Frees the queue allocated memory, this should be called by the switch
only if the queue is used by a switch */
void freeQueue(struct queue *q) {
	sem_destroy(&(q->lock));
	free(q->values);
	free(q);
}

/* Frees the switch allocated memory, calling the freeQueue before */
void freeSwitch(struct mySwitch *s) {
	for(int i = 0; i < s->portCount; i ++) {
		freeQueue(s->mQueue[i]);
	}
	free(s->mQueue);
	free(s);
}

/* Clears the screen and then prints each port number with its corresponding queue */
void printSwitchQueue(struct mySwitch *s) {
	/* cleans the screen */
	printf("\x1b[2J\x1b[H");

	printf("=================================================================\n");
	printf("QUEUE - IN MESSAGES\n");
	printf("=================================================================\n");
	for(int i = 0; i < s->portCount; i++) {
		printf("PORT #%d: ", i);
		for(int j = 0; j < QUEUE_SIZE; j++) {
			if(s->mQueue[i]->values[j])
				printf("%d ", s->mQueue[i]->values[j]);
		}
		printf("\n");
	}

	printf("=================================================================\n");
	if(lastPort > -1)
		printf("Last message read is %d from port number %d\n", lastMessage, lastPort);
	else
		printf("No messages read yet\n");
	printf("=================================================================\n");
}

void waitQueueLock(struct queue *q) {
	if(sem_wait(&(q->lock)) != 0) {
		printf("Error while trying to acquire lock on the synchronization semaphore. Exiting...");
		exit(1);
	}
}

void signalQueueLock(struct queue *q) {
	if(sem_post(&(q->lock)) != 0) {
		printf("Error while trying to release lock on the synchronization semaphore. Exiting...");
		exit(1);
	}
}

/* Reads a message from the specified queue */
int readMessageFromQueue(struct queue *q) {

	waitQueueLock(q);

	if(q->values[q->readPos] == 0) {
		signalQueueLock(q);
		return -1;
	}

	int message = q->values[q->readPos];
	q->values[q->readPos] = 0;
	q->readPos = (q->readPos + 1) % QUEUE_SIZE;

	signalQueueLock(q);

	return message;
}

/* Writes a message inside the specified queue, if it's full it won't write the value
alting the program and returning 1 as exit value */
void insertMessageIntoQueue(struct queue *q, int message) {
	waitQueueLock(q);

	if(q->writePos == q->readPos && q->values[q->readPos] != 0) {
		printf("The queue is already full! Can't write into it!\n");
		exit(1);
	}
	
	q->values[q->writePos] = message;
	q->writePos = (q->writePos + 1) % QUEUE_SIZE;
	
	signalQueueLock(q);
}

/* Consume the oldest message from the specified portNumber of the switch pointer */
int consumeMessageFromSwitch(struct mySwitch *s, int portNumber) {
	if(portNumber >= s->portCount || portNumber < 0) {
		printf("The port number %d is not defined! No message will be read!!\n", portNumber);
		exit(1);
	}
	return readMessageFromQueue(s->mQueue[portNumber]);
}

/* Inserts a specific message into the pointer switch in the queue of the portNumber specified */
void insertMessageIntoSwitch(struct mySwitch *s, int portNumber, int message) {
	if(portNumber >= s->portCount || portNumber < 0) {
		printf("The port number %d is not defined! Message %d will be ignored!\n", portNumber, message);
		exit(1);
	}

	insertMessageIntoQueue(s->mQueue[portNumber], message);
}

/* Thread function that loops indefinetely, it reads each queue of switch passed as pointer
polling through each port queue every 500ms. It prints the current state of the switch and
the last message read */
void* runSwitch(void *arg) {
	struct mySwitch *s = (struct mySwitch*)arg;
	int portNumber = 0;

	while(1) {
		portNumber = (portNumber+1) % s->portCount;
		int message = consumeMessageFromSwitch(s, portNumber);
		printSwitchQueue(s);
		if(message != -1) {
			/*printf("Read message %d from port number %d\n", message, portNumber);
			fflush(stdout);*/
			lastPort = portNumber;
			lastMessage = message;
		}
		usleep(30000);
	}
	return NULL;
}

/* Checks if the last character read from STDIN matches the argument 'c' */
int charHit(char c) {
	struct timeval tv = {0, 0};
	fd_set fds;
	FD_ZERO(&fds);
	FD_SET(STDIN_FILENO, &fds);
	
	char readChar;
	if(select(STDIN_FILENO + 1, &fds, NULL, NULL, &tv) > 0)	readChar = getchar();

	return c == readChar;
}

struct termios oldt;

/* Sets the terminal mode to avoid waiting for \n and to not echo the 
input from STDIN in the terminal */
void set_terminal_mode() {
	struct termios newt;

	// gets current terminal settings
	tcgetattr(STDIN_FILENO, &oldt);
	newt = oldt;

	// disables canonical mode and echo
	newt.c_lflag &= ~(ICANON | ECHO);
	newt.c_cc[VMIN] = 1;
	newt.c_cc[VTIME] = 0;
	tcsetattr(STDIN_FILENO, TCSANOW, &newt);
}

/* Resets the terminal mode to its original behavior */
void reset_terminal_mode() {
	tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
}

/* Thread function to write a random message into a random port of a switch */
void* writeIntoSwitch(void *arg) {
	struct mySwitch *s = (struct mySwitch*)arg;
	int i = 1;
	while(1) {
		insertMessageIntoSwitch(s, ((unsigned int)random())%10, i++);
		usleep(50000);
	}
}

int main() {

	struct mySwitch *s = createSwitch(10);

	pthread_t w_t, r_t;
	pthread_create(&r_t, NULL, runSwitch, s);
	pthread_create(&w_t, NULL, writeIntoSwitch, s);
	srandom(time(0));

	set_terminal_mode();
	while(1) {
		if(charHit('q'))
			break;
		usleep(5000);
	}
	reset_terminal_mode();

	pthread_cancel(w_t);
	pthread_cancel(r_t);
	freeSwitch(s);

	return 0;

}
