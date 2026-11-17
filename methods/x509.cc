
#include <config.h>

#include <apt-pkg/error.h>
#include <apt-pkg/acquire-method.h>
#include <apt-pkg/strutl.h>
#include <apt-pkg/fileutl.h>

#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <sys/wait.h>
#include <cctype>

#include <apti18n.h>

class X509Method : public pkgAcqMethod
{
   virtual bool Fetch(FetchItem *Itm) override;

 public:

   X509Method() : pkgAcqMethod("1.0",SingleInstance | SendConfig) {}
};


const char *getSignerIDs(const char *file, const char *sigfile,
			 string &signerIDs)
{
   pid_t pid;
   int fd[2];
   char buffer[1024];
   FILE *f;
   int status;

   if (pipe(fd) < 0)
      return "could not create pipe";

   pid = fork();
   if (pid < 0)
      return "could not spawn new process";
   else if (pid == 0)
   {
      string path = _config->Find("Dir::Bin::tcmsig", "/usr/bin/tcmsig");
      const char *argv[8];
      int argc = 0;

      close(fd[0]);
      close(STDERR_FILENO);
      dup2(fd[1], STDOUT_FILENO);
      dup2(fd[1], STDERR_FILENO);

      argv[argc++] = "tcmsig";
      argv[argc++] = "--verify";
      argv[argc++] = file;
      argv[argc++] = sigfile;
      argv[argc] = NULL;

      execvp(path.c_str(), (char**)argv);

      exit(111);
   }
   close(fd[1]);
   signerIDs = "";

   f = fdopen(fd[0], "r");

   while (1) {
      if (!fgets(buffer, 1024, f))
	 break;
      signerIDs += buffer;
   }
   fclose(f);

   while (signerIDs.empty() == false &&
	  isspace(signerIDs[signerIDs.size()-1]))
      signerIDs.erase(signerIDs.size()-1);

   waitpid(pid, &status, 0);

   if (! WIFEXITED(status))
   {
      return "Abnormal termination of the execution of tcmsig";
   }

   if (WEXITSTATUS(status) == 0)
   {
      if (signerIDs.empty() == true)
	 return "tcmsig returned no signer identifiers";
      return NULL;
   }
   else if (WEXITSTATUS(status) == 111)
   {
      return "Could not execute tcmsig to verify signature";
   }
   else
   {
      return "File was not signed with a trusted X.509 certificate. Check if a proper certificate chain was used to sign the file.";
   }
}


bool X509Method::Fetch(FetchItem *Itm)
{
   URI Get = Itm->Uri;
   string Path = Get.Host + Get.Path;
   string KeyList;

   if (Itm->SigFile.empty() == true)
      return _error->Error("No signature file specified for the X509 method");

   FetchResult Res;
   Res.Filename = Itm->DestFile;
   URIStart(Res);

   const char *msg = getSignerIDs(Path.c_str(), Itm->SigFile.c_str(), KeyList);
   if (msg != NULL)
      return _error->Error("%s", msg);

   struct stat Buf;
   if (stat(Path.c_str(),&Buf) != 0)
      return _error->Errno("stat","Failed to stat %s", Path.c_str());

   // Return a Done response
   Res.LastModified = Buf.st_mtime;
   Res.Size = Buf.st_size;
   Res.SignatureFP = KeyList;
   URIDone(Res);

   return true;
}


int main()
{
   X509Method Mth;

   return Mth.Run();
}
